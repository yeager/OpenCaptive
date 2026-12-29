#!/usr/bin/env python3
"""Compare 8933 party damage distribution with local CAPPO execution."""
import argparse
import ctypes
from pathlib import Path
import random
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CX, UC_X86_REG_CS,
    UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_DI, UC_X86_REG_IP)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        source, library = Path(tmp) / "strength.c", Path(tmp) / "strength.so"
        source.write_text('#include "captive_combat_math.h"\n'
            'unsigned strength(uint16_t word,unsigned count)'
            '{return captive_combat_party_strength(word,count);}')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        strength = ctypes.CDLL(str(library)).strength
        strength.argtypes = [ctypes.c_uint16, ctypes.c_uint]
        strength.restype = ctypes.c_uint
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        base = 0xe3f0
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_SS, 0x7000)):
            cpu.reg_write(reg, value)
        calls = []

        def intercept(uc, address, _size, _context):
            if address == 0x8c3d:
                calls.append((uc.reg_read(UC_X86_REG_AX), uc.reg_read(UC_X86_REG_CX)))
            sp = uc.reg_read(UC_X86_REG_SP)
            ret = int.from_bytes(uc.mem_read(0x70000 + sp, 2), "little")
            uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            uc.reg_write(UC_X86_REG_IP, ret)

        cpu.hook_add(UC_HOOK_CODE, intercept, begin=0x8c3d, end=0x8c3d)
        cpu.hook_add(UC_HOOK_CODE, intercept, begin=0xa029, end=0xa029)
        rng = random.Random(0x8933)
        checked = overflow = 0
        for facing in range(4):
            order = (2, 0, 3, 1)
            resolved = [0] * 4
            for i, slot in enumerate(order):
                resolved[slot] = image[base + 0x5e28 + 4 * facing + i]
            cpu.mem_write(base + 0x5e38, bytes(resolved))
            cpu.mem_write(base + 0x5e80, bytes((20, 0, 12, 0)))
            cpu.mem_write(base + 0x8d7b, b"\0\0")
            for selector in range(16):
                for inactive in range(16):
                    for word in (0, 0x2104, 0x11f1, 0xffff, rng.randrange(65536)):
                        for i in range(4):
                            cpu.mem_write(base + 0x8dc7 + i * 0x10e + 0x32,
                                          (2 if inactive & (1 << i) else 0).to_bytes(2, "little"))
                        cpu.mem_write(base + 0xb000, bytes((20, 12, 0, 0, 0, selector)) +
                                      word.to_bytes(2, "little"))
                        cpu.mem_write(0x7fffc, b"\x00\x01")
                        for reg, value in ((UC_X86_REG_SP, 0xfffc), (UC_X86_REG_DI, 0xb000),
                                           (UC_X86_REG_AX, 0)):
                            cpu.reg_write(reg, value)
                        calls.clear()
                        cpu.emu_start(0x8933, 0x100, count=2000)
                        assert cpu.reg_read(UC_X86_REG_IP) == 0x100
                        expected = strength(word, len(calls))
                        assert all(value == expected for _, value in calls), (
                            facing, selector, inactive, hex(word), calls, expected)
                        checked += 1
                        overflow += bool(calls and expected == 0xffff)
        assert overflow
        print(f"CAPPO party strength verified: {checked} cases, {overflow} overflow cases")


if __name__ == "__main__":
    main()

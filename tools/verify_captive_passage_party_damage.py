#!/usr/bin/env python3
"""Compare passage party-hit inputs with local CAPPO execution."""
import argparse
import ctypes
from pathlib import Path
import random
import subprocess
import sys
import tempfile

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_IP)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        source, library = Path(tmp) / "word.c", Path(tmp) / "word.so"
        source.write_text('#include "captive_cappo_spawn_data.c"\n'
            '__attribute__((visibility("default"))) unsigned word(unsigned d,unsigned h)'
            '{return captive_cappo_passage_damage_word(d,h);}')
        strip = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
        subprocess.run(["cc", "-shared", "-fPIC", "-fvisibility=hidden", "-ffunction-sections",
                        strip, "-I", str(root / "include"), "-I", str(root / "src/data"),
                        str(source), "-o", str(library)], check=True)
        word = ctypes.CDLL(str(library)).word
        word.argtypes = [ctypes.c_uint, ctypes.c_uint]
        word.restype = ctypes.c_uint
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0x10000, image)
        for at in (0x15036, 0x12a5b, 0x186c6):
            cpu.mem_write(at, b"\x3f\x1e")
        base = 0x1e3f0
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1e3f),
                           (UC_X86_REG_SS, 0x9000)):
            cpu.reg_write(reg, value)
        hits = []
        def skip(uc, address, _size, _context):
            if address == 0x18933:
                di = uc.reg_read(UC_X86_REG_DI)
                hits.append(int.from_bytes(uc.mem_read(base + di + 6, 2), "little"))
            sp = uc.reg_read(UC_X86_REG_SP)
            ret = int.from_bytes(uc.mem_read(0x90000 + sp, 2), "little")
            uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            uc.reg_write(UC_X86_REG_IP, ret)
        cpu.hook_add(UC_HOOK_CODE, skip, begin=0x18933, end=0x18933)
        cpu.hook_add(UC_HOOK_CODE, skip, begin=0x1a029, end=0x1a029)
        rng = random.Random(0x9887)
        cases = [(d, h) for d in range(18) for h in (0, 1, 45, 127, 128, 255)]
        cases += [(rng.randrange(65536), rng.randrange(256)) for _ in range(128)]
        for depth, high in cases:
            for entry in (0x1985c, 0x198e8):
                cpu.mem_write(base + 0x7cb3, bytes(2048))
                cpu.mem_write(base + 0x7cb3 + 12 * 64 + 20, b"\x22")
                cpu.mem_write(base + 0x5e95, b"\x14\x0c")
                cpu.mem_write(base + 0x8d79, depth.to_bytes(2, "little"))
                cpu.mem_write(base + 0x9309, bytes([high]))
                cpu.mem_write(base + 0x929b, b"\0")
                cpu.mem_write(base + 0x5e80, bytes([20 if entry == 0x1985c else 21, 0, 12, 0]))
                cpu.mem_write(base + 0x5ef5, bytes([0xc0]) * 256)
                cpu.mem_write(base + 0x5ff5, b"\0\0")
                cpu.mem_write(base + 0x6a4f, b"\xff\xff\x00\x80")
                cpu.mem_write(base + 0xb000, b"\x14\x0c")
                cpu.mem_write(0x9fffc, b"\x00\x70")
                cpu.reg_write(UC_X86_REG_SP, 0xfffc)
                cpu.reg_write(UC_X86_REG_SI, 0xb000)
                cpu.reg_write(UC_X86_REG_AX, 0x0c14)
                hits.clear()
                cpu.emu_start(entry, 0x17000, count=50000)
                expected_count = 1 if entry == 0x1985c else 2
                if len(hits) != expected_count or any(v != word(depth, high) for v in hits):
                    raise AssertionError((depth, high, hex(entry), hits, word(depth, high)))
        print(f"CAPPO passage damage inputs verified: {len(cases)} depth/random pairs")


if __name__ == "__main__":
    main()

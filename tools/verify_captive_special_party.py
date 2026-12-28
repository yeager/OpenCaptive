#!/usr/bin/env python3
"""Compare the 5354 unmatched-party decision with CAPPO 8933."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import sys
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_DS,
    UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_DI, UC_X86_REG_IP)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


class Party(ctypes.Structure):
    _fields_ = [("position", ctypes.c_uint16), ("facing", ctypes.c_uint),
                ("order", ctypes.c_uint8 * 4), ("inactive_mask", ctypes.c_uint8)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        source, library = Path(tmp) / "party.c", Path(tmp) / "party.so"
        source.write_text('#include "captive_cappo_spawn_data.c"\n'
            '__attribute__((visibility("default"))) int check(const uint8_t*m,size_t n,'
            'const CaptivePlacementParty*p,uint16_t pos)'
            '{return captive_cappo_special_party_unmatched(m,n,p,pos);}')
        strip = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
        subprocess.run(["cc", "-shared", "-fPIC", "-fvisibility=hidden", "-ffunction-sections",
            strip, "-I", str(root / "include"), "-I", str(root / "src/data"),
            str(source), "-o", str(library)], check=True)
        check = ctypes.CDLL(str(library)).check
        check.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.c_size_t,
                          ctypes.POINTER(Party), ctypes.c_uint16]
        raw = (ctypes.c_uint8 * len(image)).from_buffer_copy(image)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        base = 0xe3f0
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_SS, 0x7000)):
            cpu.reg_write(reg, value)
        matches = []
        def stop(uc, *_):
            matches.append(True)
            uc.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, stop, begin=0x8989, end=0x8989)
        count = 0
        for facing in range(4):
            for order in ((0, 1, 2, 3), (2, 0, 3, 1), (3, 2, 1, 0)):
                resolved = [0] * 4
                for i, slot in enumerate(order):
                    resolved[slot] = image[base + 0x5e28 + 4*facing + i]
                cpu.mem_write(base + 0x5e38, bytes(resolved))
                cpu.mem_write(base + 0x5e80, bytes((23, 0, 17, 0)))
                cpu.mem_write(base + 0x8d7b, b"\0\0")
                for selector in range(16):
                    raw[base + 0x9c5f] = selector
                    cpu.mem_write(base + 0xb000, bytes((23, 17, 0, 0, 0, selector, 0, 0)))
                    for inactive in range(16):
                        for i in range(4):
                            cpu.mem_write(base + 0x8dc7 + i*0x10e + 0x32,
                                          (2 if inactive & (1 << i) else 0).to_bytes(2, "little"))
                        party = Party(0x1117, facing, (ctypes.c_uint8 * 4)(*order), inactive)
                        expected = bool(check(raw, len(image), ctypes.byref(party), party.position))
                        cpu.mem_write(0x7fffc, b"\x00\x01")
                        for reg, value in ((UC_X86_REG_SP, 0xfffc), (UC_X86_REG_DI, 0xb000),
                                           (UC_X86_REG_AX, 0)):
                            cpu.reg_write(reg, value)
                        matches.clear()
                        cpu.emu_start(0x8933, 0x100, count=1000)
                        actual = not matches and cpu.reg_read(UC_X86_REG_IP) == 0x100
                        assert expected == actual, (facing, order, selector, inactive)
                        count += 1
        print(f"CAPPO unmatched party decisions verified: {count} cases")


if __name__ == "__main__":
    main()

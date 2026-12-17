#!/usr/bin/env python3
"""Compare native reveal projection with the local CAPPO DCF7 instructions."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
                               UC_X86_REG_DI, UC_X86_REG_CS, UC_X86_REG_DS)
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("native_test", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(args.cappo.read_bytes())
    if image[0xdcf7:0xdcfb] != bytes.fromhex("d3f8d3fb"):
        raise ValueError("Unexpected CAPPO projection routine")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    rng = random.Random(0xdcf7)
    cases = [(rng.randrange(65536), rng.randrange(65536), rng.randrange(16),
              *(rng.randrange(65536) for _ in range(4))) for _ in range(1000)]
    cases.extend((x, y, scale, 0, 0, 0, 0)
                 for x in (0, 1, 0x7fff, 0x8000, 0xffff)
                 for y in (0, 1, 0x7fff, 0x8000, 0xffff) for scale in range(16))
    rows = subprocess.check_output(
        [str(args.native_test.resolve()), "--reveal-project"],
        input="".join(" ".join(map(str, case)) + "\n" for case in cases),
        text=True).splitlines()
    if len(rows) != len(cases):
        raise ValueError("Native result count mismatch")
    for case, row in zip(cases, rows):
        x, y, scale, ox, oy, sx, sy = case
        cpu.mem_write(0x392dc, struct.pack("<HH", ox, oy))
        cpu.mem_write(0x3c79c, struct.pack("<HH", sx, sy))
        for reg, value in ((UC_X86_REG_AX, x), (UC_X86_REG_BX, y),
                           (UC_X86_REG_CX, scale), (UC_X86_REG_DI, 0xc79a)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x1dcf7, 0x1dd0c, count=20)
        expected = (cpu.reg_read(UC_X86_REG_AX), cpu.reg_read(UC_X86_REG_BX))
        if tuple(map(int, row.split())) != expected:
            raise AssertionError((case, row, expected))
    print(f"CAPPO reveal projection cases={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

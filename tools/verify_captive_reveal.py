#!/usr/bin/env python3
"""Compare native reveal interpolation with local CAPPO E1A1/E386."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_IP)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("native_test", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0xe1a1:0xe1a4] != bytes.fromhex("a1fc98") or image[0xe386:0xe38b] != bytes.fromhex("833ef09801"):
        raise ValueError("Unexpected CAPPO reveal routines")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    finished = []

    def boundary(uc, address, size, _):
        if address == 0x1e3cb:
            finished.append(True)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, boundary)

    def call(offset):
        cpu.mem_write(0x9fffc, struct.pack("<H", 0x7000))
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        finished.clear()
        cpu.emu_start(0x10000 + offset, 0x17000, count=2000)
        if not finished and cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("CAPPO reveal did not return")

    rng = random.Random(0xe386)
    cases = [(0, 0, 0, 0, 1), (40, 60, 70, 100, 2), (0, 0, 32768, 0, 2)]
    for i in range(600):
        x, y = rng.randrange(65536), rng.randrange(65536)
        if i % 2:
            tx, ty = (x + rng.randrange(-90, 91)) & 65535, (y + rng.randrange(-90, 91)) & 65535
        else:
            tx, ty = rng.randrange(65536), rng.randrange(65536)
        cases.append((x, y, tx, ty, rng.randrange(5)))
    output = subprocess.check_output([str(args.native_test.resolve()), "--reveal"],
        input="".join(" ".join(map(str, case)) + "\n" for case in cases), text=True).splitlines()
    if len(output) != len(cases):
        raise ValueError("Native result count mismatch")
    for case, line in zip(cases, output):
        x, y, tx, ty, ticks = case
        cpu.mem_write(0x398f0, struct.pack("<H", 1))
        cpu.mem_write(0x398f4, struct.pack("<HHHH", x, 0, y, 0))
        cpu.mem_write(0x398fc, struct.pack("<H", tx))
        cpu.mem_write(0x39900, struct.pack("<H", ty))
        call(0xe1a1)
        a, b, c, d, _ = struct.unpack("<HHHHH", cpu.mem_read(0x39904, 10))
        sx, sy = (a << 16) | b, (c << 16) | d
        done = False
        for _ in range(ticks):
            call(0xe386)
            if finished:
                done = True
                break
        a, b, c, d = struct.unpack("<HHHH", cpu.mem_read(0x398f4, 8))
        remaining, = struct.unpack("<H", cpu.mem_read(0x3990c, 2))
        expected = ((a << 16) | b, (c << 16) | d, sx, sy, remaining, int(not done))
        actual = tuple(map(int, line.split()))
        if actual != expected:
            raise ValueError(f"{case}: native={actual}, CAPPO={expected}")
    print(f"CAPPO reveal interpolation matched {len(cases)} cases")


if __name__ == "__main__":
    main()

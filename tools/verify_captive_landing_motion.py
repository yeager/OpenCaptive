#!/usr/bin/env python3
"""Compare landing motion with local CAPPO E1C7/E1ED. No data leaves the host."""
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
    if image[0xe1c7:0xe1ca] != bytes.fromhex("a1b098") or image[0xe1ed:0xe1f0] != bytes.fromhex("a1ba98"):
        raise ValueError("Unexpected CAPPO landing routines")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    boundary = []

    def hook(uc, address, size, _):
        if address in (0x1e223, 0x1e22f):
            boundary.append(address)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, hook)

    def write(offset, data):
        cpu.mem_write(0x30000 + offset, data)

    def read(offset, length):
        return bytes(cpu.mem_read(0x30000 + offset, length))

    def call(offset):
        boundary.clear()
        cpu.mem_write(0x9fffc, struct.pack("<H", 0x7000))
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x10000 + offset, 0x17000, count=2000)
        if not boundary and cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("CAPPO landing routine did not return")

    rng = random.Random(0xe1ed)
    cases = [(1, 0, 0, 0, 0, 1), (4, 10, 20, 12, 21, 3)]
    for i in range(500):
        x, y = rng.randrange(65536), rng.randrange(65536)
        if i % 3:
            tx, ty = (x + rng.randrange(-100, 101)) & 65535, (y + rng.randrange(-100, 101)) & 65535
        else:
            tx, ty = rng.randrange(65536), rng.randrange(65536)
        cases.append((1 if i % 2 else 4, x, y, tx, ty, rng.randrange(105)))
    output = subprocess.check_output([str(args.native_test.resolve()), "--landing-motion"],
        input="".join(" ".join(map(str, case)) + "\n" for case in cases), text=True).splitlines()
    if len(output) != len(cases):
        raise ValueError("Native result count mismatch")
    for case, line in zip(cases, output):
        state, x, y, tx, ty, ticks = case
        write(0x98ba, struct.pack("<H", state))
        write(0x98a8, struct.pack("<HHHH", x, 0, y, 0))
        write(0x98b0, struct.pack("<HH", tx, ty))
        call(0xe1c7)
        for _ in range(ticks):
            call(0xe1ed)
            if boundary:
                state = 0 if boundary[0] == 0x1e22f else 2
                break
        xh, xl, yh, yl = struct.unpack("<HHHH", read(0x98a8, 8))
        sxh, sxl, syh, syl, remaining = struct.unpack("<HHHHH", read(0x98bc, 10))
        expected = ((xh << 16) | xl, (yh << 16) | yl, (sxh << 16) | sxl,
                    (syh << 16) | syl, remaining, state)
        actual = tuple(map(int, line.split()))
        if actual != expected:
            raise ValueError(f"{case}: native={actual}, CAPPO={expected}")
    print(f"CAPPO landing motion matched {len(cases)} cases")


if __name__ == "__main__":
    main()

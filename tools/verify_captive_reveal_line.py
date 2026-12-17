#!/usr/bin/env python3
"""Compare native reveal lines with CAPPO DDC6 plotting instructions."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_MEM_WRITE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
                               UC_X86_REG_DX, UC_X86_REG_CS, UC_X86_REG_DS,
                               UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_SP,
                               UC_X86_REG_IP)
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("native_test", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(args.cappo.read_bytes())
    if image[0xddc6:0xddc9] != bytes.fromhex("5053e8"):
        raise ValueError("Unexpected CAPPO line routine")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.mem_write(0x1000a, b"\x00")  # linear work-map plotting mode
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_ES, 0x6000), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    pixels = []

    def record(uc, access, address, size, value, _):
        if 0x60000 <= address < 0x65000:
            if size != 1 or value != 0x1f:
                raise AssertionError((address, size, value))
            pixels.append(address - 0x60000)

    cpu.hook_add(UC_HOOK_MEM_WRITE, record)
    rng = random.Random(0xddc6)
    cases = [(0, 0, 0, 0), (1, 1, 2, 1), (2, 2, 1, 2),
             (65535, 65535, 3, 3), (143, 111, 150, 120)]
    cases.extend(tuple(rng.randrange(-20, 165) & 65535 for _ in range(4))
                 for _ in range(500))
    rows = subprocess.check_output(
        [str(args.native_test.resolve()), "--reveal-line"],
        input="".join(" ".join(map(str, case)) + "\n" for case in cases),
        text=True).splitlines()
    if len(rows) != len(cases):
        raise ValueError("Native result count mismatch")
    for case, row in zip(cases, rows):
        x0, y0, x1, y1 = case
        for reg, value in ((UC_X86_REG_AX, x0), (UC_X86_REG_BX, y0),
                           (UC_X86_REG_CX, x1), (UC_X86_REG_DX, y1),
                           (UC_X86_REG_SP, 0xfffc)):
            cpu.reg_write(reg, value)
        cpu.mem_write(0x9fffc, struct.pack("<H", 0x7000))
        pixels.clear()
        cpu.emu_start(0x1ddc6, 0x17000, count=100000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise AssertionError("CAPPO line did not return")
        digest = 2166136261
        for pixel in pixels:
            digest = ((digest ^ pixel) * 16777619) & 0xffffffff
        if tuple(map(int, row.split())) != (digest, len(pixels)):
            raise AssertionError((case, row, digest, len(pixels), pixels[:10]))
    print(f"CAPPO reveal line cases={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

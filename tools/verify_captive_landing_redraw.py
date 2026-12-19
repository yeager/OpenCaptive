#!/usr/bin/env python3
"""Compare ordinary landing redraws with local CAPPO, without exporting data."""
import argparse
from pathlib import Path
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
                                   UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_BX)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x71a1:0x71a6] != bytes.fromhex("32ff e8c3ff"):
        raise ValueError("unexpected CAPPO redraw entry")
    families = (*range(0x1e, 0x2a, 2), 0x34, 0x36, 0x60)
    cases = [family | bit for family in families if family != 0x22
             for bit in (0, 1, 0x80, 0x81)]
    native = subprocess.check_output([str(args.helper.resolve()), "--redraw-cell"],
        input="".join(f"{cell}\n" for cell in cases), text=True).splitlines()
    if len(native) != len(cases):
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_ES, 0x3000), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    def word(offset, value):
        cpu.mem_write(0x30000 + offset, struct.pack("<H", value))

    def call(offset):
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x10000 + offset, 0x17000, count=3000)

    differences = 0
    for i, (cell, result) in enumerate(zip(cases, native)):
        x, y = 2 + i % 60, 2 + i % 28
        position = (y << 8) | x
        for offset, value in ((0x5e80, x), (0x5e82, y), (0x5e84, i % 4),
                              (0x5e95, position), (0x92d6, 0x5b), (0x92d8, 0),
                              (0x8cfd, i % 2), (0x6207, 0x100), (0x6209, 0xfc),
                              (0x620b, 0xffff), (0x620d, 0x8881)):
            word(offset, value)
        at = 0x30000 + 0x7cb3 + y * 64 + x
        cpu.mem_write(at, bytes([cell]))
        cpu.reg_write(UC_X86_REG_BX, 0)
        call(0x71a1)
        queued = int.from_bytes(cpu.mem_read(0x36209, 2), "little") == 0xf4
        call(0x73d1)
        actual = cpu.mem_read(at, 1)[0]
        differences += not queued or int(result) != actual
    print(f"Landing redraw cases={len(cases)}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

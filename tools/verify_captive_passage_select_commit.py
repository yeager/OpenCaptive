#!/usr/bin/env python3
"""Compare the 6E88 passage selection effects with local CAPPO."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_DX)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x6e88:0x6e91] != bytes.fromhex("c704ffff c74402ffff"):
        raise ValueError("Unexpected CAPPO selection commit")
    rng = random.Random(0x6e88)
    cases = []
    for cell in range(256):
        for index in range(4):
            x, y = rng.randrange(64), rng.randrange(32)
            pos = y * 256 + x
            records = [(rng.randrange(65536), rng.randrange(256), rng.randrange(256),
                        rng.randrange(2)) for _ in range(4)]
            records[index] = (pos, *records[index][1:])
            cases.append((pos, cell, index, records))
    payload = "".join(" ".join(map(str, (pos, cell, *(v for r in records for v in r)))) + "\n"
                      for pos, cell, _, records in cases)
    lines = subprocess.check_output([str(args.helper.resolve()), "--passage-select-commit"],
                                    input=payload, text=True).splitlines()
    if len(lines) != len(cases):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    for (pos, cell, index, records), line in zip(cases, lines):
        at = 0x30000 + 0x7cb3 + (pos >> 8) * 64 + (pos & 255)
        cpu.mem_write(0x35e95, struct.pack("<H", pos))
        cpu.mem_write(at, bytes([cell]))
        for i, record in enumerate(records):
            cpu.mem_write(0x393ae + 4*i, struct.pack("<HBB", *record[:3]))
            cpu.mem_write(0x393be + i, bytes([record[3]]))
        cpu.reg_write(UC_X86_REG_SP, 0xff00)
        cpu.reg_write(UC_X86_REG_SI, 0x93ae + 4*index)
        cpu.reg_write(UC_X86_REG_DX, index)
        cpu.emu_start(0x16e88, 0x16ea2, count=200)
        actual = [1, cpu.mem_read(at, 1)[0]]
        for i in range(4):
            actual.extend((*struct.unpack("<HBB", cpu.mem_read(0x393ae + 4*i, 4)),
                           cpu.mem_read(0x393be + i, 1)[0]))
        if list(map(int, line.split())) != actual:
            raise ValueError(f"Selection commit mismatch at cell {cell}, index {index}")
    print(f"Passage selection commits compared={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

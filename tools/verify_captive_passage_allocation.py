#!/usr/bin/env python3
"""Compare CAPPO 6E51 allocation against the native helper using local data."""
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
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
                                   UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS)
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x6e51:0x6e53] != bytes.fromhex("32ed"):
        raise ValueError("Unexpected CAPPO allocation entry")
    rng = random.Random(0x6e51)
    cases = []
    for n in range(600):
        pos = rng.randrange(65536)
        direction = rng.randrange(256)
        bh = 0x20 if n % 2 else rng.randrange(256)
        cell = rng.randrange(256)
        records = [(rng.randrange(65536), rng.randrange(256), rng.randrange(256),
                    rng.choice((0, 0, 1, 255))) for _ in range(4)]
        cases.append((pos, direction, bh, cell, records))
    payload = "".join(" ".join(map(str, (p, d, b, c, *(v for r in rs for v in r)))) + "\n"
                      for p, d, b, c, rs in cases)
    native = subprocess.check_output([str(args.helper.resolve()), "--passage-allocate"],
                                     input=payload, text=True).splitlines()
    if len(native) != len(cases):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    stopped = []

    def stop(machine, address, size, _):
        if address in (0x16e69, 0x16e85):
            stopped.append(address)
            machine.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop)
    for (pos, direction, bh, cell, records), line in zip(cases, native):
        cpu.mem_write(0x38d6b, struct.pack("<H", 0x7cb3))
        cpu.mem_write(0x37cb3, bytes([cell]))
        cpu.mem_write(0x35e84, bytes([direction]))
        for i, (p, d, f, a) in enumerate(records):
            cpu.mem_write(0x393ae + 4*i, struct.pack("<HBB", p, d, f))
            cpu.mem_write(0x393be + i, bytes([a]))
        cpu.reg_write(UC_X86_REG_CX, pos & 255)
        cpu.reg_write(UC_X86_REG_BX, (bh << 8) | (pos >> 8))
        cpu.reg_write(UC_X86_REG_AX, 0)
        stopped.clear()
        cpu.emu_start(0x16e51, 0x17000, count=200)
        if not stopped:
            raise ValueError("Allocation did not reach its continuation")
        actual = [int(stopped[0] == 0x16e85), cpu.mem_read(0x37cb3, 1)[0]]
        for i in range(4):
            actual.extend((*struct.unpack("<HBB", cpu.mem_read(0x393ae + 4*i, 4)),
                           cpu.mem_read(0x393be + i, 1)[0]))
        if list(map(int, line.split())) != actual:
            raise ValueError("Allocation mismatch")
    print(f"Passage allocations compared={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

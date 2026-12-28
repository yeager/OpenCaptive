#!/usr/bin/env python3
"""Compare CAPPO's command branch with the native passage input classifier."""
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
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
        UC_X86_REG_CX, UC_X86_REG_DI, UC_X86_REG_BX, UC_X86_REG_IP, UC_X86_REG_EFLAGS)
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x6dcf:0x6dd3] != bytes.fromhex("5152b7ff"):
        raise ValueError("Unexpected CAPPO command entry")
    rng = random.Random(0x6dcf)
    cases = [(rng.randrange(256), rng.choice((0x67, 0x68, rng.randrange(65536))),
              rng.randrange(256), rng.randrange(2), rng.choice((0, 0x1e, 0x5e, rng.randrange(256))),
              rng.randrange(2), rng.randrange(2)) for _ in range(5000)]
    payload = "".join(" ".join(map(str, case)) + "\n" for case in cases)
    lines = subprocess.check_output([str(args.helper.resolve()), "--passage-input"],
                                    input=payload, text=True).splitlines()
    if len(lines) != len(cases):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    result = {}

    def hook(machine, address, size, _):
        ip = address - 0x10000
        if ip == 0x6dd3:
            machine.reg_write(UC_X86_REG_DI, 0x7cb3)
            machine.reg_write(UC_X86_REG_IP, 0x6dd6)
        elif ip == 0x6dff:
            result["direction"] = machine.reg_read(UC_X86_REG_BX) & 255
        elif ip == 0x6e49:
            flags = machine.reg_read(UC_X86_REG_EFLAGS)
            machine.reg_write(UC_X86_REG_EFLAGS, (flags & ~0x40) | (result["equal"] << 6))
            machine.reg_write(UC_X86_REG_IP, 0x6e4c)
        elif ip in (0x6de2, 0x6e4e, 0x6e26, 0x6e27, 0x6e37, 0x6e1e, 0x6e51):
            result["branch"] = {0x6de2: 0, 0x6e4e: 0, 0x6e26: 1, 0x6e27: 2,
                                0x6e37: 3, 0x6e1e: 4, 0x6e51: 5}[ip]
            machine.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, hook)
    for (cell, x, direction, latch, command, both, equal), line in zip(cases, lines):
        result.clear()
        result.update(direction=0xfe, equal=equal)
        cpu.mem_write(0x37cb3, bytes([cell]))
        cpu.mem_write(0x35e84, bytes([direction]))
        cpu.mem_write(0x392fe, struct.pack("<H", latch))
        cpu.mem_write(0x392cf, bytes([command]))
        cpu.mem_write(0x393be, bytes([1, 1, 1, 1] if both else [0, 0, 0, 0]))
        cpu.reg_write(UC_X86_REG_CX, x)
        cpu.emu_start(0x16dcf, 0x17000, count=200)
        actual = [result.get("branch"), result["direction"]]
        if list(map(int, line.split())) != actual:
            raise ValueError(f"Passage input mismatch for {(cell, x, direction, latch, command, both, equal)}"
                             f": native={line}, CAPPO={actual}")
    print(f"Passage input branches compared={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

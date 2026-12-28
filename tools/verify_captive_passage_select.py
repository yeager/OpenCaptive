#!/usr/bin/env python3
"""Compare the command-strip selection boundary with local CAPPO."""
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
        UC_X86_REG_SP, UC_X86_REG_CX, UC_X86_REG_IP)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x6f96:0x6f9e] != bytes.fromhex("e8effec606d6921e"):
        raise ValueError("Unexpected CAPPO command selection")
    rng = random.Random(0x6f99)
    cases = []
    for _ in range(5000):
        x = rng.choice((0x51, 0x52, 0x7c, 0x7d, rng.randrange(65536)))
        cell = rng.randrange(256)
        active = rng.randrange(2)
        command = rng.choice((0, 0, rng.randrange(256)))
        pos = rng.randrange(65536)
        records = [rng.randrange(65536) for _ in range(4)]
        if rng.randrange(2):
            records[rng.randrange(4)] = pos
        cases.append((x, cell, active, command, pos, *records))
    payload = "".join(" ".join(map(str, case)) + "\n" for case in cases)
    lines = subprocess.check_output([str(args.helper.resolve()), "--passage-select"],
                                    input=payload, text=True).splitlines()
    if len(lines) != len(cases):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xff00)):
        cpu.reg_write(reg, value)
    result = []
    trace = []

    def hook(machine, address, size, _):
        ip = address - 0x10000
        trace.append(hex(ip))
        if len(trace) > 20:
            del trace[0]
        if ip == 0x6f96:
            result.extend((1, 0x1e))
            machine.emu_stop()
        elif ip in (0x6f6d, 0x6f7a, 0x6fa1, 0x6ff6, 0x6f99):
            result.extend((1, 0x1e) if ip == 0x6f99 else (0, 0))
            machine.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, hook)
    for case, line in zip(cases, lines):
        x, cell, active, command, pos, *records = case
        result.clear()
        cpu.mem_write(0x35e82, struct.pack("<H", active))
        cpu.mem_write(0x35e84, b"\0")
        cpu.mem_write(0x392fa, struct.pack("<H", x))
        cpu.mem_write(0x392cf, bytes([command]))
        cpu.mem_write(0x35e95, struct.pack("<H", pos))
        for i, record in enumerate(records):
            cpu.mem_write(0x393ae + 4*i, struct.pack("<H", record))
        cpu.reg_write(UC_X86_REG_CX, cell << 8)
        cpu.reg_write(UC_X86_REG_SP, 0xff00)
        try:
            cpu.emu_start(0x16f5c, 0x17000, count=200)
        except Exception as exc:
            raise ValueError(f"CAPPO execution failed for {case}, trace={trace}") from exc
        if list(map(int, line.split())) != result:
            raise ValueError(f"Selection mismatch: {case}, native={line}, CAPPO={result}")
    print(f"Passage selections compared={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Compare CAPPO E2E4 target scanning using synthetic marker records."""
import argparse
from pathlib import Path
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_DI, UC_X86_REG_CS,
                               UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP)
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("native_test", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(args.cappo.read_bytes())
    if image[0xe2e4:0xe2e9] != bytes.fromhex("833ef09800"):
        raise ValueError("Unexpected CAPPO reveal selector")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    cpu.reg_write(UC_X86_REG_SS, 0x9000)
    cpu.mem_write(0x31456, struct.pack("<11H", *(1 << i for i in range(11))))
    boundary = []

    def stop(uc, address, size, _):
        if address in (0x1e30c, 0x1e34a, 0x1e34b):
            boundary.append(address)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop)
    cases = [(mask, position, marker)
             for mask in (0, 1, 3, 0x1ff, 0x3ff, 0x7ff, 0x155)
             for position in range(151) for marker in (1, 2, 10)]
    rows = subprocess.check_output(
        [str(args.native_test.resolve()), "--reveal-target"],
        input="".join(" ".join(map(str, case)) + "\n" for case in cases),
        text=True).splitlines()
    if len(rows) != len(cases):
        raise ValueError("Native result count mismatch")
    for (mask, position, marker), row in zip(cases, rows):
        cpu.mem_write(0x392f2, struct.pack("<H", mask))
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.mem_write(0x39650, bytes(600))
        if position:
            cpu.mem_write(0x39653 + (position - 1) * 4, bytes([marker]))
        boundary.clear()
        cpu.emu_start(0x1e2e4, 0x1e400, count=2000)
        if not boundary:
            raise AssertionError("CAPPO selector did not reach a boundary")
        if boundary[0] in (0x1e30c, 0x1e34a):
            expected = (0, 0, 0, 0)
        else:
            index = (cpu.reg_read(UC_X86_REG_DI) - 0x93f4) // 4
            marker_index = struct.unpack("<H", cpu.mem_read(0x3990e, 2))[0]
            expected = (1, marker_index + 1, index, cpu.reg_read(UC_X86_REG_AX))
        if tuple(map(int, row.split())) != expected:
            raise AssertionError(((mask, position, marker), row, expected))
    print(f"CAPPO reveal target cases={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

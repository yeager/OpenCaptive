#!/usr/bin/env python3
"""Compare discovery commits against local CAPPO E3C8 using Unicorn."""
import argparse
from pathlib import Path
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local CAPPO.EXE or DOS archive")
    parser.add_argument("native_test", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0xe3c8:0xe3cb] != bytes.fromhex("e8edff"):
        raise ValueError("Unexpected CAPPO discovery routine")
    table = image[0xe3f * 16 + 0x1456:0xe3f * 16 + 0x1456 + 22]
    if len(table) != 22:
        raise ValueError("Missing CAPPO discovery table")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.mem_write(0x31456, table)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    cpu.reg_write(UC_X86_REG_SS, 0x9000)
    reached = []

    def stop(uc, address, size, _):
        if address == 0x1e3db:
            reached.append(True)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop)
    masks = [high | low for high in (0, 0x8000) for low in range(0x800)]
    rows = subprocess.check_output(
        [str(args.native_test.resolve()), "--discovery"],
        input="".join(f"{mask}\n" for mask in masks), text=True).splitlines()
    if len(rows) != len(masks):
        raise AssertionError("Native result count mismatch")
    for mask, row in zip(masks, rows):
        index = next((i for i in range(11) if not mask & (1 << i)), None)
        expected = (0, 0, mask)
        if index is not None:
            cpu.mem_write(0x392f2, struct.pack("<H", mask))
            cpu.mem_write(0x3990e, struct.pack("<H", index))
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            reached.clear()
            cpu.emu_start(0x1e3c8, 0x1e3e1, count=100)
            if not reached:
                raise AssertionError("CAPPO discovery commit did not finish")
            committed = struct.unpack("<H", cpu.mem_read(0x392f2, 2))[0]
            expected = (1, index + 1, committed)
        if tuple(map(int, row.split())) != expected:
            raise AssertionError((mask, row, expected))
    print(f"CAPPO discovery cases={len(masks)}, differences=0")


if __name__ == "__main__":
    main()

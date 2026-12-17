#!/usr/bin/env python3
"""Compare CAPPO's auxiliary-map marking with native reveal indices."""
import argparse
from pathlib import Path
import subprocess

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_MEM_WRITE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_DI,
                                   UC_X86_REG_CX, UC_X86_REG_BX)
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x659F:0x65A7] != bytes.fromhex("8a2d80e57e80fd60"):
        raise ValueError("unexpected CAPPO map reveal routine")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    cases = [(x, y, code) for y in range(32) for x in range(64)
             for code in (0x00, 0x60, 0x61, 0xE0, 0xE1, 0xFF)]
    output = subprocess.check_output(
        [str(args.native_helper.resolve()), "--reveal"],
        input="".join(f"{x} {y} {code}\n" for x, y, code in cases), text=True)
    rows = output.splitlines()
    if len(rows) != len(cases):
        raise ValueError("native helper returned an incomplete result")
    writes = []
    def record(uc, access, address, size, value, user):
        writes.append((address, size, value))
    cpu.hook_add(UC_HOOK_MEM_WRITE, record)
    aux_base = 0x30000 + 0x84D3
    for (x, y, code), row in zip(cases, rows):
        index = y * 64 + x
        cpu.mem_write(0x30000 + 0x7CB3 + index, bytes([code]))
        cpu.mem_write(aux_base, bytes(2048))
        cpu.reg_write(UC_X86_REG_DI, 0x7CB3 + index)
        cpu.reg_write(UC_X86_REG_CX, x)
        cpu.reg_write(UC_X86_REG_BX, y)
        writes.clear()
        cpu.emu_start(0x1659F, 0x165E0, count=80)
        values = list(map(int, row.split()))
        if values[0] != len(values) - 1:
            raise AssertionError(row)
        expected = {(aux_base + n, 1, 0x80) for n in values[1:]}
        if set(writes) != expected:
            raise AssertionError((x, y, code, writes, expected))
    print(f"CAPPO auxiliary map reveal cases={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Check the CAPPO placement continuation when the party occupies the slot.

This isolates the branch with the original busy word set. It does not infer
when the live game sets that word.
"""
import argparse
from pathlib import Path

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local DOS archive or executable")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if module[0x4E76:0x4E7A] != bytes.fromhex("807c0266"):
        raise ValueError("Unexpected CAPPO placement entry")
    base = 0x1E3F0
    compared = 0
    for code in range(256):
        for redraw_gate in (0, 1):
            cpu = Uc(UC_ARCH_X86, UC_MODE_16)
            cpu.mem_map(0, 0x200000)
            cpu.mem_write(0x10000, module)
            record = bytes((23, 17, code, 0, 0, 0x25, 4, 0))
            cpu.mem_write(base + 0x5EF5, record)
            cpu.mem_write(base + 0x5E80, bytes((23, 0, 17, 0)))
            cpu.mem_write(base + 0x8D7B, b"\x01\x00")
            cpu.mem_write(base + 0x92AF, bytes((redraw_gate,)))
            cpu.mem_write(base + 0x7CB3 + 17 * 64 + 23, b"\xa0")
            cpu.mem_write(0x9FFFC, b"\x00\x70")
            for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                               (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xFFFC),
                               (UC_X86_REG_SI, 0x5EF5)):
                cpu.reg_write(reg, value)
            draws = []

            def intercept_draw(uc, address, size, data):
                sp = uc.reg_read(UC_X86_REG_SP)
                target = int.from_bytes(uc.mem_read(0x90000 + sp, 2), "little")
                uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xFFFF)
                uc.reg_write(UC_X86_REG_IP, target)
                draws.append(True)

            cpu.hook_add(UC_HOOK_CODE, intercept_draw, begin=0x1A029, end=0x1A029)
            cpu.emu_start(0x14E76, 0x17000, count=1000)
            expected = bytearray(record)
            if not redraw_gate:
                expected[5] ^= 0x80
            if (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or
                bytes(cpu.mem_read(base + 0x5EF5, 8)) != expected or
                bytes(cpu.mem_read(base + 0x7CB3 + 17 * 64 + 23, 1)) != b"\xa0" or
                len(draws) != int(not redraw_gate)):
                raise ValueError(f"Unexpected continuation for {code:02x}/{redraw_gate}")
            compared += 1
    print(f"Party-occupied placement continuations checked={compared}, differences=0")


if __name__ == "__main__":
    main()

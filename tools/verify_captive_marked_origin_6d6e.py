#!/usr/bin/env python3
"""Verify the 6Dh/6Eh marked-origin continuation against local CAPPO."""
import argparse
from pathlib import Path

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local DOS archive or executable")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if module[0x4C96:0x4C99] != bytes.fromhex("fe4c06"):
        raise ValueError("Unexpected CAPPO placement entry")
    base = 0x1E3F0
    table = 0x0E3F * 16 + 0x9C0C
    compared = 0
    for code in (0x6D, 0x6E):
        for direction in range(4):
            for selector in range(16):
                selection = module[table + 9 * direction + selector]
                if selection & 0x80:
                    continue
                for timer in (0, 2, 255):
                    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                    cpu.mem_map(0, 0x200000)
                    cpu.mem_write(0x10000, module)
                    record = bytes((62, 3, code, 0x81, 0,
                                    (direction << 6) | selector, timer, 0))
                    cpu.mem_write(base + 0x5EF5, record)
                    cell = base + 0x7CB3 + 254
                    cpu.mem_write(cell, b"\xab")
                    cpu.mem_write(0x9FFFC, b"\x00\x70")
                    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xFFFC),
                                       (UC_X86_REG_SI, 0x5EF5)):
                        cpu.reg_write(reg, value)
                    cpu.emu_start(0x14C96, 0x17000, count=1000)
                    expected = bytearray(record)
                    expected[5] = (record[5] & 0xE0) | selection
                    expected[6] = (timer - 1) & 255
                    # The surrounding slot pass clears bit 7 after this call.
                    if (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or
                        bytes(cpu.mem_read(base + 0x5EF5, 8)) != expected or
                        bytes(cpu.mem_read(cell, 1)) != b"\x2b"):
                        raise ValueError(f"Continuation differs for {code:02x}/{direction}/{selector}/{timer}")
                    compared += 1
    if not compared:
        raise ValueError("No matching table entries")
    print(f"{compared} marked-origin continuations verified")


if __name__ == "__main__":
    main()

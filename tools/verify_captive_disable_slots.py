#!/usr/bin/env python3
"""Verify which represented inventory records CAPPO prepares on disable."""
import argparse
from pathlib import Path

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_DI, UC_X86_REG_SI,
                               UC_X86_REG_IP, UC_X86_REG_AX, UC_X86_REG_EFLAGS)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, image)
    cpu.mem_write(0x30000, image[0xe3f0:0xe3f0 + 0x9bd0])
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x8000), (UC_X86_REG_SP, 0xff00),
                       (UC_X86_REG_DI, 0x8dc7), (UC_X86_REG_AX, 0)):
        cpu.reg_write(reg, value)
    record = 0x8dc7
    cpu.mem_write(0x30000 + 0x92ae, b"\0")
    for offset in range(0x36, 0xbe, 4):
        cpu.mem_write(0x30000 + record + offset, b"\0\1\0\xff")
    prepared = []

    def hook(uc, address, size, unused):
        if address == 0x183c1:
            uc.emu_stop()
        elif address in (0x15d88, 0x18419):
            if address == 0x15d88:
                prepared.append(uc.reg_read(UC_X86_REG_SI) - record)
            # Simulate successful map placement and return from the call.
            sp = uc.reg_read(UC_X86_REG_SP)
            ret = int.from_bytes(uc.mem_read(0x80000 + sp, 2), "little")
            uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            uc.reg_write(UC_X86_REG_EFLAGS, uc.reg_read(UC_X86_REG_EFLAGS) | 0x40)
            uc.reg_write(UC_X86_REG_IP, ret)

    cpu.hook_add(UC_HOOK_CODE, hook)
    cpu.emu_start(0x1835a, 0x183c1, count=5000)
    represented = [offset for offset in prepared if 0x96 <= offset <= 0xba]
    if represented != list(range(0xba, 0x95, -4)):
        raise AssertionError(f"unexpected represented preparation offsets {represented}")
    print("CAPPO disable visits ten represented inventory records in descending order")


if __name__ == "__main__":
    main()

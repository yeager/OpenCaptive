#!/usr/bin/env python3
"""Compare the first passage placement ordinal with local CAPPO."""
import argparse
from pathlib import Path
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
                                   UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x9887:0x988b] != bytes.fromhex("8b0e798d"):
        raise ValueError("Unexpected CAPPO passage routine")
    cases = [(depth, high, gate) for depth in (*range(18), 255, 65535)
             for high in range(256) for gate in (0, 255)]
    native = subprocess.check_output(
        [str(args.helper.resolve()), "--passage-ordinal"],
        input="".join(f"{d} {h} {g}\n" for d, h, g in cases),
        text=True).splitlines()
    if len(native) != len(cases):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_ES, 0x3000), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    reached = []

    def observe(machine, address, size, _):
        if address == 0x16f35:
            reached.append(True)
            machine.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, observe)

    def word(offset, value):
        cpu.mem_write(0x30000 + offset, struct.pack("<H", value))

    def call(offset):
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x10000 + offset, 0x17000, count=200)

    for (depth, high, gate), expected in zip(cases, native):
        word(0x8d79, depth)
        word(0x9309, high)
        cpu.mem_write(0x3929b, bytes([gate]))
        word(0x5e95, 0x0c14)
        cpu.mem_write(0x39c71, b"\x71\x18")
        word(0x5ff5, 0)
        word(0x5efd, 0x8888)
        call(0x9887)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("Passage calculation did not return")
        reached.clear()
        call(0x6eff)
        if not reached:
            raise ValueError("Placement writer was not reached")
        actual = cpu.mem_read(0x39c73, 1)[0]
        if actual != int(expected):
            raise ValueError(f"Ordinal mismatch for {depth}/{high}/{gate}")
        record = bytes(cpu.mem_read(0x35efd, 8))
        if record != bytes((20, 12, 0x71, 0x18, actual, 4, 0x14, 1)):
            raise ValueError("Placement ring record mismatch")
    print(f"Passage placement ordinals compared={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

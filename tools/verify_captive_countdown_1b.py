#!/usr/bin/env python3
"""Compare effect-free 1Bh record countdowns with local CAPPO."""
import argparse
from pathlib import Path
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x5374:0x5377] != bytes.fromhex("8b4c02"):
        raise ValueError("unexpected CAPPO countdown")
    results = subprocess.check_output(
        [str(args.helper.resolve()), "--countdown-records-1b"], text=True).splitlines()
    cases = [(state, flags, marker) for state in (0, 1, 2, 3, 4, 0x7f, 0x80, 0x81, 0xff)
             for flags in range(256) if flags & 0x10 for marker in range(2)]
    if len(results) != len(cases):
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    # Exclude DOS drawing and its private display cache. Compare the record
    # and shared position, which the native runtime owns.
    for address in (0x1A014, 0x1A021, 0x173D1, 0x16EA3):
        cpu.mem_write(address, b"\xc3")
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    checked = 0
    for (state, flags, marker), line in zip(cases, results):
        done, position, next_state, next_flags, record_position = map(int, line.split())
        if not done:
            continue
        cpu.mem_write(0x30200, bytes((0x20, 0x10, state, flags)))
        cpu.mem_write(0x35e95, b"\xaa\xaa")
        cpu.mem_write(0x30000 + 0x7cb3 + 16 * 64 + 32, bytes((marker << 7,)))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_SI, 0x200)
        cpu.emu_start(0x15374, 0x17000, count=200)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("countdown reached an unsupported effect")
        actual_position = int.from_bytes(cpu.mem_read(0x35e95, 2), "little")
        actual_state, actual_flags = cpu.mem_read(0x30202, 2)
        actual_record_position = int.from_bytes(cpu.mem_read(0x30200, 2), "little")
        if (actual_position, actual_state, actual_flags, actual_record_position) != (
                position, next_state, next_flags, record_position):
            raise ValueError(f"countdown mismatch at {state=}, {flags=}, {marker=}")
        checked += 1
    print(f"1Bh countdowns compared={checked}, deferred={len(cases) - checked}, differences=0")


if __name__ == "__main__":
    main()

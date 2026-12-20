#!/usr/bin/env python3
"""Compare effect-free position countdowns with local CAPPO in Unicorn."""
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
    if image[0x5277:0x527A] != bytes.fromhex("8b4c02"):
        raise ValueError("unexpected position updater")
    cases = [(state, flags, cell) for state in (0, 1, 2, 3, 0x1E, 0x32, 0x7F, 0x80, 0x81, 0xFF)
             for flags in range(256)
             if not flags & 0x10 for cell in range(256)]
    result = subprocess.run([str(args.helper.resolve()), "--idle-records-50-map"],
        input="".join(f"{s} {f} {c}\n" for s, f, c in cases), text=True,
        capture_output=True, check=True).stdout.splitlines()
    if len(result) != len(cases):
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    # Sound and redraw are separate host effects. Stop at their entry points.
    for address in (0x1A014, 0x1A021, 0x16EA3):
        cpu.mem_write(address, b"\xc3")
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    compared = 0
    cell_address = 0x30000 + 0x7CB3 + 16 * 64 + 32
    for (state, flags, cell), line in zip(cases, result):
        done, position, next_state, next_flags, next_cell = map(int, line.split())
        if not done:
            continue
        cpu.mem_write(0x30200, bytes((0x20, 0x10, state, flags)))
        cpu.mem_write(0x35E95, b"\xaa\xaa")
        cpu.mem_write(cell_address, bytes((cell,)))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x200)
        cpu.emu_start(0x15277, 0x17000, count=200)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("countdown reached an unsupported effect")
        actual = bytes(cpu.mem_read(0x30200, 4)) + bytes(cpu.mem_read(cell_address, 1))
        expected = position.to_bytes(2, "little") + bytes((next_state, next_flags, next_cell))
        position_word = int.from_bytes(cpu.mem_read(0x35E95, 2), "little")
        if actual != expected or position_word != 0x1020:
            raise ValueError(f"countdown differs at state={state}, flags={flags}, cell={cell}")
        compared += 1
    print(f"Position countdowns compared={compared}, differences=0")


if __name__ == "__main__":
    main()

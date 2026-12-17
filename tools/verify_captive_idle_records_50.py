#!/usr/bin/env python3
"""Compare record-only 0x50 updater branches with local CAPPO."""
import argparse
from pathlib import Path
import subprocess

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
        UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP, UC_X86_REG_EFLAGS)

    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x5277:0x527a] != bytes.fromhex("8b4c02"):
        raise ValueError("unexpected CAPPO record updater")
    native = [tuple(map(int, line.split())) for line in subprocess.check_output(
        [str(args.native_helper.resolve()), "--idle-records-50"], text=True).splitlines()]
    states = (0, 1, 2, 3, 4, 0x1e, 0x7f, 0x80, 0xfe, 0xff)
    cases = [(state, flags) for state in states for flags in range(256) if flags & 0x10]
    if len(native) != len(cases):
        raise ValueError("invalid native result length")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    # Skip drawing calls, which do not change the record.
    for address in (0x1a014, 0x1a021):
        cpu.mem_write(address, b"\xc3")
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_EFLAGS, 2)):
        cpu.reg_write(reg, value)
    differences = 0
    for (state, flags), expected in zip(cases, native):
        cpu.mem_write(0x30200, bytes((0x20, 0x10, state, flags)))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_SI, 0x200)
        cpu.emu_start(0x15277, 0x17000, count=100)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("idle updater did not return")
        raw = bytes(cpu.mem_read(0x30200, 4))
        actual = (int.from_bytes(raw[:2], "little"), raw[2], raw[3])
        if actual != expected:
            if differences < 4:
                print(f"Mismatch state={state} flags={flags}: native={expected}, CAPPO={actual}")
            differences += 1
    print(f"Idle 0x50 record cases checked={len(cases)}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Compare native movement classification with local CAPPO in Unicorn.

Direct cell statuses and the dungeon caller's handling of them are checked
separately. Record-dependent cells require separate checks. No executable or
memory image is written.
"""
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
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX,
        UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_DI, UC_X86_REG_SI,
        UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
        UC_X86_REG_EFLAGS, UC_X86_REG_IP)
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    # Check the expected entry instructions before executing local code.
    if image[0x6284:0x6288] != bytes.fromhex("53518aeb"):
        raise ValueError("unexpected CAPPO movement helper")
    native = list(map(int, subprocess.check_output(
        [str(args.native_helper.resolve())], text=True).split()))
    if len(native) != 128 * 4 or any(n not in (0, 1) for n in native):
        raise ValueError("invalid native classification")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_EFLAGS, 2)):
        cpu.reg_write(reg, value)
    checked = differences = 0
    for code in range(128):
        # These branches consult position records rather than returning a
        # classification from the cell alone.
        if code == 0x1B or 0x50 <= code <= 0x5F:
            continue
        for direction in range(4):
            cpu.mem_write(0x30000, bytes(65536))
            cpu.mem_write(0x30000 + 0x8CFD, b"\x03\x00")
            cpu.mem_write(0x30000 + 0x7CB3, bytes([code]) * 2048)
            cpu.mem_write(0x9FFFC, b"\x00\x70")
            for reg, value in ((UC_X86_REG_SP, 0xFFFC), (UC_X86_REG_CX, 32),
                               (UC_X86_REG_BX, 16), (UC_X86_REG_DX, direction),
                               (UC_X86_REG_AX, 0), (UC_X86_REG_DI, 0),
                               (UC_X86_REG_SI, 0)):
                cpu.reg_write(reg, value)
            cpu.emu_start(0x16284, 0x17000, count=3000)
            if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                raise ValueError("movement helper did not return")
            blocked = bool(cpu.reg_read(UC_X86_REG_CX) & 0x8000)
            differences += blocked != bool(native[code * 4 + direction])
            checked += 1
    print(f"Direct movement cases checked={checked}, differences={differences}")
    if differences:
        return 1
    # The dungeon caller accepts some negative helper statuses. Compare
    # against the phase-aware oracle rather than the helper's sign bit.
    import sys
    subprocess.run([sys.executable,
                    str(Path(__file__).with_name("verify_captive_setup_steps.py")),
                    str(args.cappo_exe), str(args.native_helper), "--mode", "dungeon"],
                   check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

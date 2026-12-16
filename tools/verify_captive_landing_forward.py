#!/usr/bin/env python3
"""Compare packed forward positions with local CAPPO code in Unicorn.

The executable stays on the local machine. No image or memory is written.
"""
import argparse
from pathlib import Path
import struct
import subprocess
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
        UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x2A8B:0x2A99] != bytes.fromhex("e85b0002cd02df8ac18ae3a3955e"):
        raise ValueError("unexpected CAPPO forward-position entry")
    cases = [(x, y, d) for y in range(32) for x in range(64) for d in range(4)]
    cases += [(x, y, d) for x in (0, 1, 63, 64, 127, 128, 254, 255)
              for y in (0, 1, 31, 32, 127, 128, 254, 255) for d in range(4)]
    output = subprocess.check_output([str(args.native_helper.resolve()), "--forward"],
        input="".join(f"{x} {y} {d}\n" for x, y, d in cases), text=True)
    native = list(map(int, output.split()))
    if len(native) != len(cases):
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    differences = 0
    for (x, y, direction), expected in zip(cases, native):
        cpu.mem_write(0x35E84, struct.pack("<H", direction))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        for reg, value in ((UC_X86_REG_SP, 0xFFFC), (UC_X86_REG_BX, 0xFF00 | y),
                           (UC_X86_REG_CX, x), (UC_X86_REG_AX, 0)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x12A8B, 0x17000, count=100)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("forward-position routine did not return")
        actual = struct.unpack("<H", cpu.mem_read(0x35E95, 2))[0]
        differences += actual != expected
    print(f"Forward positions checked={len(cases)}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

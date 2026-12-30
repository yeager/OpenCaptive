#!/usr/bin/env python3
"""Compare the native ship outline with isolated local CAPPO rendering."""
import argparse
from pathlib import Path
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (
    UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP,
)

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("build_dir", type=Path)
    args = parser.parse_args()
    module = unpack_lzexe(args.exe.read_bytes())
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x50000, module[:0xE3F0])
    for reg, value in ((UC_X86_REG_CS, 0x5000), (UC_X86_REG_DS, 0x7000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    tool = args.build_dir / "captive_holamap_pan_check"
    cases = 0
    for scale in (0, 3, 6, 7, 8):
        for heading in (0, 32, 64, 96, 128, 192, 254):
            for x, y in ((0, 0), (1234, -2345), (-15, 23)):
                cpu.mem_write(0x70000, module[0xE3F0:0xE3F0 + 0x10000])
                for offset, values in (
                    (0x92DA, (scale, 72, 56)),
                    (0x98C6, (x & 65535, 0, y & 65535, 0, heading)),
                    (0x98BA, (0,)), (0x98F0, (0,)),
                ):
                    cpu.mem_write(0x70000 + offset, struct.pack("<" + "H" * len(values), *values))
                cpu.mem_write(0x1BAA0, bytes(160 * 112))
                cpu.mem_write(0x9FFFC, b"\x00\xff")
                cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
                cpu.emu_start(0x5DCA8, 0x5FF00, count=3_000_000)
                if cpu.reg_read(UC_X86_REG_IP) != 0xFF00:
                    raise RuntimeError("CAPPO outline routine did not return")
                pixels = bytes(cpu.mem_read(0x1BAA0, 160 * 112))
                original = {(i % 160, i // 160) for i, v in enumerate(pixels)
                            if v and i % 160 < 144}
                output = subprocess.check_output(
                    [str(tool), "--ship-outline", str(args.exe), str(scale),
                     str(x), str(y), str(heading)], text=True)
                native = {tuple(map(int, line.split())) for line in output.splitlines()}
                if original != native:
                    raise SystemExit(f"Outline mismatch at scale={scale} heading={heading} "
                                     f"position=({x},{y})")
                cases += 1
    print(f"Native ship outline matches CAPPO in {cases} cases")


if __name__ == "__main__":
    main()

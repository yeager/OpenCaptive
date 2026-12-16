#!/usr/bin/env python3
"""Compare landing-neighbor movement against local GM and CAPPO emulation.

The comparison uses GM's translated map before CAPPO runtime modifications.
It does not establish a complete landing handoff or record-dependent movement.
No executable, map or memory image is written.
"""
import argparse
from pathlib import Path
import struct
import subprocess
from verify_captive_gm_map import original_map_bytes, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gm_exe", type=Path)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    parser.add_argument("params", nargs=4, type=lambda s: int(s, 0))
    args = parser.parse_args()
    if any(not 0 <= p <= 65535 for p in args.params):
        parser.error("parameters must be 16-bit words")
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX,
        UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_DI, UC_X86_REG_SI,
        UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
        UC_X86_REG_EFLAGS, UC_X86_REG_IP)
    gm = unpack_lzexe(args.gm_exe.read_bytes())
    cells, x, y = original_map_bytes(gm, args.params)
    if not (x < 64 and y < 32):
        raise ValueError("GM landing position is outside the map")
    native = list(map(int, subprocess.check_output(
        [str(args.native_helper.resolve()), "--generated-landing",
         *map(str, args.params)]).split()))
    if len(native) != 4 or any(n not in (0, 1) for n in native):
        raise ValueError("invalid native landing classification")
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x6284:0x6288] != bytes.fromhex("53518aeb"):
        raise ValueError("unexpected CAPPO movement helper")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    data = 0x30000
    cpu.mem_write(data + 0x8CFD, struct.pack("<H", 3))
    cpu.mem_write(data + 0x7CB3, cells)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_EFLAGS, 2)):
        cpu.reg_write(reg, value)
    differences = passages = unresolved = 0
    for direction in range(4):
        nx = x + (0, -1, 0, 1)[direction]
        ny = y + (-1, 0, 1, 0)[direction]
        if 0 <= nx < 64 and 0 <= ny < 32:
            code = cells[ny * 64 + nx] & 0x7F
            if code == 0x1B or 0x50 <= code <= 0x5F:
                unresolved += 1
                continue
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        for reg, value in ((UC_X86_REG_SP, 0xFFFC), (UC_X86_REG_CX, x),
                           (UC_X86_REG_BX, y), (UC_X86_REG_DX, direction),
                           (UC_X86_REG_AX, 0), (UC_X86_REG_DI, 0),
                           (UC_X86_REG_SI, 0)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x16284, 0x17000, count=3000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("movement helper did not return")
        status = cpu.reg_read(UC_X86_REG_CX) >> 8
        target = cpu.mem_read(data + cpu.reg_read(UC_X86_REG_DI), 1)[0]
        blocked = bool(status & 0x80 or target & 0x80)
        passages += not blocked
        differences += blocked != bool(native[direction])
    print(f"Landing directions checked={4 - unresolved}, original passages={passages}, "
          f"differences={differences}, unresolved={unresolved}")
    return int(differences != 0 or unresolved != 0)


if __name__ == "__main__":
    raise SystemExit(main())

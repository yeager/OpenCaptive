#!/usr/bin/env python3
"""Compare the native navigation grid with local CAPPO instructions using Unicorn."""
import argparse
import ctypes
from pathlib import Path
import random
import struct

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_library", type=Path)
    parser.add_argument("--opening-dump", type=Path,
                        help="optional local centered scale-8 DOSBox memory dump")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS,
                                   UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_SP,
                                   UC_X86_REG_IP)

    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0xD036:0xD03B] != bytes.fromhex("c60640c414"):
        raise ValueError("unexpected CAPPO grid entry")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x50000, image)
    # Select the VGA byte-per-pixel branch.
    cpu.mem_write(0x5000A, b"\0")
    for reg, value in ((UC_X86_REG_CS, 0x5000), (UC_X86_REG_DS, 0x7000),
                       (UC_X86_REG_ES, 0x1BAA), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    draw = ctypes.CDLL(str(args.native_library.resolve())).captive_navigation_grid_draw
    draw.argtypes = [ctypes.POINTER(ctypes.c_uint32), ctypes.c_size_t,
                     ctypes.c_uint16, ctypes.c_uint16, ctypes.c_uint16,
                     ctypes.c_uint32]
    draw.restype = None
    rng = random.Random(0xD036)
    cases = [(scale, 72, 56) for scale in range(9)]
    cases += [(scale, (72 + rng.randint(-40, 40)) & 0xFFFF,
               (56 + rng.randint(-40, 40)) & 0xFFFF)
              for scale in range(9) for _ in range(40)]
    cases += [(rng.randrange(9), rng.randrange(65536), rng.randrange(65536))
              for _ in range(100)]
    for scale, x, y in cases:
        cpu.mem_write(0x792DA, struct.pack("<HHH", scale, x, y))
        cpu.mem_write(0x1BAA0, bytes(160 * 112))
        cpu.mem_write(0x9FFFC, struct.pack("<H", 0xFF00))
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x5D036, 0x5FF00, count=3000000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xFF00:
            raise AssertionError("CAPPO grid did not return")
        original = cpu.mem_read(0x1BAA0, 160 * 112)
        native = (ctypes.c_uint32 * (144 * 112))()
        draw(native, 144, scale, x, y, 20)
        for row in range(112):
            for col in range(144):
                if native[row * 144 + col] != original[row * 160 + col]:
                    raise AssertionError((scale, x, y, col, row,
                                          native[row * 144 + col],
                                          original[row * 160 + col]))
    print(f"CAPPO navigation grid cases={len(cases)}, differences=0")
    if args.opening_dump:
        memory = args.opening_dump.read_bytes()
        if len(memory) != 0x100000:
            raise ValueError("expected a complete DOSBox memory dump")
        grid = (ctypes.c_uint32 * (144 * 112))()
        draw(grid, 144, 8, 72, 56, 20)
        total = matched = 0
        for y in range(112):
            for x in range(144):
                if not grid[y * 144 + x]:
                    continue
                total += 1
                if memory[0xA0000 + (y + 55) * 320 + x + 32] & 31 == 20:
                    matched += 1
        # The cursor or another overlay can cover a small part of the grid.
        if matched * 100 < total * 98:
            raise AssertionError(f"VGA grid position differs: {matched}/{total}")
        print(f"Centered VGA grid visible at (32,55): {matched}/{total} pixels")


if __name__ == "__main__":
    main()

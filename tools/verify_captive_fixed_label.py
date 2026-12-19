#!/usr/bin/env python3
"""Compare fixed holomap label metadata and pixels with local CAPPO code."""
import argparse
from pathlib import Path
import subprocess
import struct

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_BP, UC_X86_REG_DX,
                               UC_X86_REG_BX, UC_X86_REG_SI)
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("native_check", type=Path)
    args = parser.parse_args()
    lines = subprocess.check_output(
        [str(args.native_check.resolve()), "--label-info", str(args.cappo)], text=True
    ).splitlines()
    module = unpack_lzexe(args.cappo.read_bytes())
    for line, style in zip(lines, (8, 10)):
        dx, dy, advance, color, three, encoded = line.split()
        dx, dy, advance, color, square = map(int, (dx, dy, advance, color, three))
        text = bytes.fromhex(encoded)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0x10000, module)
        data = 0x1E3F0
        cpu.mem_write(data, module[0xE3F0:0xE3F0 + 0x10000])
        cpu.mem_write(0x1000A, b"\x00")
        cpu.mem_write(data + 0xC442, b"\xff")
        cpu.mem_write(data + 0xC444, struct.pack("<H", 0x96))
        cpu.mem_write(0x9FFFC, struct.pack("<H", 0xFF00))
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                           (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xFFFC),
                           (UC_X86_REG_BP, 56), (UC_X86_REG_DX, 72),
                           (UC_X86_REG_BX, style), (UC_X86_REG_SI, 0x9500)):
            cpu.reg_write(reg, value)
        # Clear the work surface without touching the executable or data segment.
        # Compare changed bytes against the original surface instead.
        surface = 0x1BAA0
        before = bytes(cpu.mem_read(surface, 160 * 112))
        cpu.emu_start(0x1D710, 0x1FF00, count=100000)
        after = bytes(cpu.mem_read(surface, len(before)))
        expected = set()
        pos = ((72 + dx) & 0xFFFF) << 16
        row = (56 + dy) & 0xFFFF
        for char in text:
            if char != 32:
                col = (pos >> 16) & 0xFFFF
                expected.add((col, row))
                if square:
                    expected.update((((col - 1) & 0xFFFF, row),
                                     ((col - 1) & 0xFFFF, (row - 1) & 0xFFFF),
                                     (col, (row - 1) & 0xFFFF)))
            pos = (pos + advance) & 0xFFFFFFFF
        changed = {(i % 160, i // 160) for i, (a, b) in enumerate(zip(before, after))
                   if a != b}
        visible = {(x, y) for x, y in expected if x < 160 and y < 112}
        wrong_color = sum(after[y * 160 + x] != color for x, y in visible)
        if changed - visible or wrong_color or not changed:
            raise ValueError(f"Style {style}: extra pixels={len(changed - visible)}, "
                             f"wrong colors={wrong_color}, changed={len(changed)}")
        print(f"Style {style}: pixels={len(visible)}, differences=0")
    if len(lines) != 2:
        raise ValueError("Expected two native labels")


if __name__ == "__main__":
    main()

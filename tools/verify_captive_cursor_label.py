#!/usr/bin/env python3
"""Compare native cursor labels with CAPPO's keyboard cursor routine."""
import argparse
import ctypes
from pathlib import Path
import random

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_IP)
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    module = unpack_lzexe(args.cappo.read_bytes())
    native = ctypes.CDLL(str(args.library.resolve())).captive_navigation_cursor_label
    native.argtypes = [ctypes.c_uint16] * 3 + [ctypes.c_char_p]
    native.restype = ctypes.c_bool
    normalize = ctypes.CDLL(str(args.library.resolve())).captive_navigation_cursor_normalize
    normalize.argtypes = [ctypes.c_uint16] * 3
    normalize.restype = ctypes.c_uint16
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    data = 0x1E3F0
    cpu.mem_write(data, module[0xE3F0:0xE3F0 + 0x10000])
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    rng = random.Random(1)
    cases = [(596, 4684, 0)]
    cases.extend((rng.randrange(65536), rng.randrange(65536), rng.randrange(9))
                 for _ in range(4999))
    for x, y, scale in cases:
        for offset, value in ((0x92DA, scale), (0x92DC, x), (0x92DE, y)):
            cpu.mem_write(data + offset, value.to_bytes(2, "little"))
        cpu.reg_write(UC_X86_REG_SP, 0xFF00)
        # Stop after the two D1DD calls, before display dispatch.
        cpu.emu_start(0x1D533, 0x1D5B2, count=1000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xD5B2:
            raise ValueError("CAPPO cursor routine did not reach the label boundary")
        west = bytes(cpu.mem_read(data + 0xC99C, 4))
        north = bytes(cpu.mem_read(data + 0xC9A1, 4))
        result = ctypes.create_string_buffer(10)
        if not native(x, y, scale, result) or result.value != west + b"-" + north:
            raise ValueError(f"Cursor label differs at {x},{y}, scale {scale}")
        for offset, cursor, center in ((0x92DC, x, 72), (0x92DE, y, 56)):
            expected = int.from_bytes(cpu.mem_read(data + offset, 2), "little")
            if normalize(cursor, center, scale) != expected:
                raise ValueError(f"Cursor normalization differs at {cursor}, scale {scale}")
    print(f"Cursor labels and positions compared={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

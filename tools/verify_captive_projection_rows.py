#!/usr/bin/env python3
"""Compare native projection rows with local CAPPO instructions using Unicorn."""
import argparse
import ctypes as c
from pathlib import Path
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_library", type=Path)
    parser.add_argument("--unpacked", action="store_true", help="Read an already unpacked local image")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import UC_X86_REG_CS, UC_X86_REG_DS

    raw = args.cappo_exe.read_bytes()
    image = raw if args.unpacked else unpack_lzexe(raw)
    base = 0xe3f * 16
    if len(image) < base + 0xa2cf or image[0x9972:0x9975] != bytes.fromhex("b83f0e"):
        raise ValueError("Unexpected CAPPO image")
    tables = [image[base + offset:base + offset + 10] for offset in (0xa2bb, 0xa2b1, 0xa2c5)]
    array = c.c_uint8 * 10
    native = c.CDLL(str(args.native_library.resolve())).captive_navigation_projection_rows
    native.argtypes = [c.c_uint16] + [c.POINTER(c.c_uint8)] * 4
    native.restype = None
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x30000, image[:0x10000])
    cpu.mem_write(base, image[base:base + 0x10000])
    cpu.reg_write(UC_X86_REG_CS, 0x3000)
    cpu.reg_write(UC_X86_REG_DS, 0xe3f)
    for depth in range(65536):
        cpu.mem_write(base + 0x8d79, depth.to_bytes(2, "little"))
        cpu.emu_start(0x30000 + 0x9972, 0x30000 + 0x99c4, count=500)
        expected = cpu.mem_read(base + 0xa2a7, 10)
        result = array()
        native(depth, *(array.from_buffer_copy(t) for t in tables), result)
        if bytes(result) != expected:
            raise AssertionError(f"Projection mismatch at depth {depth}")
    print("CAPPO projection rows matched for all 65536 depths")


if __name__ == "__main__":
    main()

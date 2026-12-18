#!/usr/bin/env python3
"""Compare party slot selection with local CAPPO routines in Unicorn."""
import argparse
import ctypes
import itertools
from pathlib import Path

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CX, UC_X86_REG_DX,
                                   UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_IP)

    module = unpack_lzexe(args.cappo.read_bytes())
    byte = ctypes.c_uint8
    ptr = ctypes.POINTER(byte)
    native = ctypes.CDLL(str(args.library.resolve())).captive_cappo_party_selection
    native.argtypes = [ptr, ctypes.c_size_t, ctypes.c_uint16, ptr, byte, byte, ptr,
                       ctypes.POINTER(byte)]
    native.restype = ctypes.c_bool
    image = (byte * len(module)).from_buffer_copy(module)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    data = 0x1E3F0
    cpu.mem_write(data, module[0xE3F0:0xE3F0 + 0x10000])
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    def run(offset):
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x10000 + offset, 0x17000, count=1000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError(f"routine {offset:04x} did not return")

    compared = 0
    for direction in range(4):
        for order in itertools.permutations(range(4)):
            cpu.mem_write(data + 0x5E84, direction.to_bytes(2, "little"))
            cpu.mem_write(data + 0x8DBD, bytes(order))
            run(0x5626)
            expected = bytes(cpu.mem_read(data + 0x5E38, 4))
            for selector in range(16):
                mask = 0
                for i, value in enumerate(expected):
                    cpu.reg_write(UC_X86_REG_AX, value)
                    cpu.reg_write(UC_X86_REG_CX, selector << 9)
                    cpu.reg_write(UC_X86_REG_DX, 0)
                    run(0x93D9)
                    if cpu.reg_read(UC_X86_REG_DX) & 255:
                        mask |= 1 << i
                for inactive in range(16):
                    slots = (byte * 4)()
                    result = byte()
                    if not native(image, len(module), direction, (byte * 4)(*order),
                                  selector, inactive, slots, ctypes.byref(result)):
                        raise ValueError("native selection rejected valid inputs")
                    if bytes(slots) != expected or result.value != mask & ~inactive:
                        raise ValueError("native selection differs from CAPPO")
                    compared += 1
    print(f"Party selections compared={compared}, differences=0")


if __name__ == "__main__":
    main()

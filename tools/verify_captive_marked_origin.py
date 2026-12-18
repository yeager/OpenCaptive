#!/usr/bin/env python3
"""Compare marked FEh origin continuations with local CAPPO in Unicorn."""
import argparse
import ctypes
from pathlib import Path
import random

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_IP)

    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    byte = ctypes.c_uint8

    class Slots(ctypes.Structure):
        _fields_ = [("slots", byte * 256), ("cursor", ctypes.c_uint16)]

    lib = ctypes.CDLL(str(args.library.resolve()))
    run = lib.captive_cappo_placement_expire_pass_detailed
    run.argtypes = [ctypes.POINTER(Slots), byte, ctypes.POINTER(ctypes.c_size_t),
                    ctypes.POINTER(byte), ctypes.c_size_t, ctypes.POINTER(byte),
                    ctypes.c_size_t, ctypes.c_uint16, ctypes.c_void_p, ctypes.c_void_p]
    run.restype = ctypes.c_bool
    image = (byte * len(module)).from_buffer_copy(module)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    cpu.mem_write(0x1000E, b"\x00")  # Disable drawing only.
    cpu.mem_write(0x12340, b"\x3f\x1e")
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    rng = random.Random(720)
    table = 0x0E3F * 16 + 0x9C0C
    for trial in range(768):
        mode = 1 + trial % 3
        direction = (trial // 3) % 4
        selectors = [i for i in range(16) if not module[table + 9 * direction + i] & 0x80]
        selector = rng.choice(selectors)
        position = 254 + 256 * ((trial // 12) % 8)
        slots = Slots()
        active = (trial // 24) % 32 * 8
        for offset in range(0, 256, 8):
            entry = bytearray(rng.randbytes(8))
            entry[0] |= 0x80
            entry[1] = rng.randrange(256) if offset < active else rng.randrange(128)
            slots.slots[offset:offset + 8] = entry
        timer = (0, 2, 255)[trial % 3]
        slots.slots[active:active + 8] = bytes((position % 64, position // 64, 0x70, 0x81,
                                               0, (direction << 6) | selector, timer, 0))
        slots.cursor = rng.randrange(32) * 8
        original, cursor = bytes(slots.slots), slots.cursor
        grid = (byte * 2048)()
        grid[position] = 0x80 | (trial & 0x7F)
        original_grid = bytes(grid)
        offset = ctypes.c_size_t()
        if not run(ctypes.byref(slots), 0, ctypes.byref(offset), image, len(module),
                   grid, 2048, mode, None, None):
            raise ValueError(f"Native pass deferred at {trial}")
        base = 0x1E3F0
        cpu.mem_write(base + 0x92C4, b"\x00")
        cpu.mem_write(base + 0x8CFD, mode.to_bytes(2, "little"))
        cpu.mem_write(base + 0x5EF5, original)
        cpu.mem_write(base + 0x5FF5, cursor.to_bytes(2, "little"))
        cpu.mem_write(base + 0x7CB3, original_grid)
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x15042, 0x15063, count=50000)
        if (cpu.reg_read(UC_X86_REG_IP) != 0x5063 or
            bytes(cpu.mem_read(base + 0x5EF5, 256)) != bytes(slots.slots) or
            int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little") != slots.cursor or
            bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)):
            actual = bytes(cpu.mem_read(base + 0x5EF5, 256))
            expected = bytes(slots.slots)
            differences = [i for i in range(256) if actual[i] != expected[i]]
            raise ValueError(f"Marked origin pass differs at {trial}: "
                             f"ip={cpu.reg_read(UC_X86_REG_IP):04x}, "
                             f"slot offsets={differences[:20]}, "
                             f"last={actual[248:].hex()}/{expected[248:].hex()}, "
                             f"cursor={int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), 'little')}/{slots.cursor}, "
                             f"map_changed={bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)}")
    print("Marked origin passes compared=768, differences=0")


if __name__ == "__main__":
    main()

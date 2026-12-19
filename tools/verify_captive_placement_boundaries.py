#!/usr/bin/env python3
"""Compare supported out-of-map placement steps with local CAPPO."""
import argparse
import ctypes
from pathlib import Path

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_IP)
    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    data = 0x0E3F * 16
    if module[data + 0x1321] != 0:
        raise ValueError("Unexpected dummy cell")
    byte = ctypes.c_uint8
    class Slots(ctypes.Structure):
        _fields_ = [("slots", byte * 256), ("cursor", ctypes.c_uint16)]
    run = ctypes.CDLL(str(args.library.resolve())).captive_cappo_placement_expire_pass_at_party
    run.argtypes = [ctypes.POINTER(Slots), byte, ctypes.POINTER(ctypes.c_size_t),
                    ctypes.POINTER(byte), ctypes.c_size_t, ctypes.POINTER(byte),
                    ctypes.c_size_t, ctypes.c_uint16, ctypes.c_void_p,
                    ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint16, ctypes.c_uint]
    run.restype = ctypes.c_bool
    image = (byte * len(module)).from_buffer_copy(module)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    cpu.mem_write(0x1000E, b"\x00")
    base = 0x1E3F0
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    def skip_draw(uc, address, size, _):
        sp = uc.reg_read(UC_X86_REG_SP)
        target = int.from_bytes(uc.mem_read(0x90000 + sp, 2), "little")
        uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xFFFF)
        uc.reg_write(UC_X86_REG_IP, target)

    cpu.hook_add(UC_HOOK_CODE, skip_draw, begin=0x1A029, end=0x1A029)
    compared = deferred = 0
    table = data + 0x9C0C
    for direction in range(4):
        selector = next(i for i in range(16) if module[table + 9 * direction + i] & 0x80)
        for along in (0, 1, 15, 30, 31):
            x = 0 if direction == 1 else 63 if direction == 3 else min(along * 2, 63)
            y = 0 if direction == 0 else 31 if direction == 2 else along
            for source in (0x22, 0x60, 0x61, 0x69, 0x6C, 0x70, 0x72):
                for cell in (0, 0x20, 0x38, 0x3A, 0xA0):
                    for mode in (1, 2, 3):
                        slots = Slots()
                        for i in range(0, 256, 8):
                            slots.slots[i] = slots.slots[i + 1] = 0xC0
                        record = bytes((x, y, source, 0, 0, direction << 6 | selector, 4, 0))
                        slots.slots[0:8] = record
                        original = bytes(slots.slots)
                        grid = (byte * 2048)()
                        grid[y * 64 + x] = cell
                        original_grid = bytes(grid)
                        offset = ctypes.c_size_t()
                        if not run(ctypes.byref(slots), 0, ctypes.byref(offset), image,
                                   len(module), grid, 2048, mode, None, None, None, 0xFFFF, 0):
                            deferred += 1
                            continue
                        cpu.mem_write(base + 0x5EF5, original)
                        cpu.mem_write(base + 0x7CB3, original_grid)
                        cpu.mem_write(base + 0x8CFD, bytes((mode, 0)))
                        cpu.mem_write(base + 0x929B, b"\x00")
                        cpu.mem_write(base + 0x5FF5, b"\x00\x00")
                        cpu.mem_write(0x9FFFC, b"\x00\x70")
                        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
                        cpu.emu_start(0x15042, 0x15063, count=50000)
                        if (cpu.reg_read(UC_X86_REG_IP) != 0x5063 or
                            bytes(cpu.mem_read(base + 0x5EF5, 256)) != bytes(slots.slots) or
                            int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little") != slots.cursor or
                            bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)):
                            raise ValueError(f"Boundary mismatch at {x},{y}/{direction}, "
                                             f"source={source:02x}, cell={cell:02x}, mode={mode}")
                        compared += 1
    if not compared:
        raise ValueError("No supported boundary cases")
    print(f"Boundary placement cases={compared}, deferred={deferred}, differences=0")


if __name__ == "__main__":
    main()

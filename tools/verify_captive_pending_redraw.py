#!/usr/bin/env python3
"""Compare pending placement updates with local CAPPO, without rendering."""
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
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if module[0x4DF3:0x4DF6] != bytes.fromhex("bd2400"):
        raise ValueError("Unexpected CAPPO pending placement entry")
    byte = ctypes.c_uint8
    class Slots(ctypes.Structure):
        _fields_ = [("slots", byte * 256), ("cursor", ctypes.c_uint16)]
    class StepRecord(ctypes.Structure):
        _fields_ = [("position", ctypes.c_uint16), ("state", byte), ("flags", byte)]
    class StepRecords(ctypes.Structure):
        _fields_ = [("code_1b", StepRecord * 4), ("code_50", StepRecord * 4), ("valid", byte)]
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
    cpu.mem_write(0x12340, b"\x3f\x1e")
    # Disable drawing at A029 while retaining the placement logic.
    cpu.mem_write(0x1000E, b"\x00")
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_ES, 0x1E3F), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    rng = random.Random(501)
    for trial in range(2048):
        slots = Slots()
        for offset in range(0, 256, 8):
            entry = bytearray(rng.randbytes(8))
            entry[0] |= 0x80
            entry[1] |= 0x80
            slots.slots[offset:offset + 8] = entry
        low_source = trial % 2 == 0
        source = rng.choice([n for n in range(0x67) if n not in (0x60, 0x61)]
                            if low_source else
                            [n for n in range(0x67, 256) if n != 0x6C])
        entry = bytearray((rng.randrange(64), rng.randrange(32), source,
                           rng.randrange(256), rng.randrange(256),
                           rng.randrange(256) | 0x10,
                           rng.choice((0, *range(2, 256))), rng.randrange(256)))
        slots.slots[248:256] = entry
        slots.cursor = rng.randrange(32) * 8
        original, cursor = bytes(slots.slots), slots.cursor
        grid = (byte * 2048)()
        # 71A6 may redraw the target after 4DF3. Select supported
        # families and compare after the original queue has been drained.
        supported = [*range(0x14), *range(0x18, 0x1b), 0x1b, *range(0x1c, 0x22),
                     *range(0x24, 0x2a), *range(0x2a, 0x30), 0x33, 0x34, 0x35,
                     0x36, 0x37, *range(0x38, 0x60), *range(0x60, 0x80)]
        for cell in range(2048):
            grid[cell] = rng.randrange(256)
        target = rng.choice(supported)
        if (target & 0x7e == 0x1e and source == 0x59 or
            target & 0x7e == 0x26 and source in (0x1a, 0x5a)):
            entry[2] = 0x22
            slots.slots[248:256] = entry
            original = bytes(slots.slots)
            source = 0x22
        grid[entry[1] * 64 + entry[0]] = target | (rng.randrange(2) << 7)
        original_grid = bytes(grid)
        steps = StepRecords()
        ctypes.memset(ctypes.byref(steps), 0xff, ctypes.sizeof(steps))
        steps.valid = 1
        if target == 0x1b:
            steps.code_1b[trial % 4].position = (entry[1] << 8) | entry[0]
        offset = ctypes.c_size_t()
        if not run(ctypes.byref(slots), 0, ctypes.byref(offset), image, len(module),
                   grid, 2048, 3, ctypes.byref(steps), None):
            raise ValueError("Native pending pass deferred")
        base = 0x1E3F0
        for i, record in enumerate(steps.code_1b):
            cpu.mem_write(base + 0x5EA3 - 4 * i, bytes(record))
        cpu.mem_write(base + 0x5EF5, original)
        cpu.mem_write(base + 0x7CB3, original_grid)
        cpu.mem_write(base + 0x8CFD, b"\x03\x00")
        cpu.mem_write(base + 0x6207, bytes.fromhex("0001fc00ffff8188"))
        cpu.mem_write(base + 0x5FF5, cursor.to_bytes(2, "little"))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_DS, 0x1E3F)
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5 + 248)
        cpu.emu_start(0x14C96, 0x17000, count=500)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError(f"CAPPO pending update did not return trial={trial} ip={cpu.reg_read(UC_X86_REG_IP):04x} source={source:02x} cell={grid[entry[1]*64+entry[0]]:02x}")
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x173D1, 0x17000, count=3000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError(f"CAPPO redraw queue did not drain at trial {trial}")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5 + 248)
        cpu.emu_start(0x15054, 0x1505E, count=30)
        actual = bytes(cpu.mem_read(base + 0x5EF5, 256))
        actual_cursor = int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little")
        if (actual != bytes(slots.slots) or actual_cursor != slots.cursor or
            bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)):
            raise ValueError(f"Pending mismatch trial={trial} source={source:02x} cell={target:02x} slots={actual != bytes(slots.slots)} cursor={actual_cursor}/{slots.cursor} mapdiff={[(i,a,b) for i,(a,b) in enumerate(zip(cpu.mem_read(base + 0x7CB3, 2048), grid)) if a!=b][:8]}")
    for trial in range(256):
        slots = Slots()
        for offset in range(0, 256, 8):
            entry = bytearray(rng.randbytes(8))
            if rng.randrange(3) == 0:
                entry[0] = rng.randrange(64)
                entry[1] = rng.randrange(32)
                entry[2] = rng.choice([n for n in range(0x67, 256) if n != 0x6C])
                entry[5] |= 0x10
                entry[6] = rng.randrange(2, 256)
            else:
                entry[0] |= 0x80
                entry[1] |= 0x80
            slots.slots[offset:offset + 8] = entry
        slots.cursor = rng.randrange(32) * 8
        original, cursor = bytes(slots.slots), slots.cursor
        grid = (byte * 2048)()
        offset = ctypes.c_size_t()
        if not run(ctypes.byref(slots), 0, ctypes.byref(offset), image, len(module),
                   grid, 2048, 3, None, None):
            raise ValueError(f"Native full pass deferred at trial {trial}")
        base = 0x1E3F0
        cpu.mem_write(base + 0x5EF5, original)
        cpu.mem_write(base + 0x5FF5, cursor.to_bytes(2, "little"))
        cpu.reg_write(UC_X86_REG_DS, 0x1E3F)
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x15042, 0x15063, count=50000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x5063:
            raise ValueError("CAPPO full pass did not finish")
        actual = bytes(cpu.mem_read(base + 0x5EF5, 256))
        actual_cursor = int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little")
        if actual != bytes(slots.slots) or actual_cursor != slots.cursor:
            raise ValueError(f"Pending full-pass mismatch at trial {trial}")
    print("Pending placement updates compared=2048, full passes=256, differences=0")


if __name__ == "__main__":
    main()

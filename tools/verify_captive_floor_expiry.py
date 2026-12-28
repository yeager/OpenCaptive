#!/usr/bin/env python3
"""Compare ordinary floor-cell slot expiration with local CAPPO."""
import argparse
import ctypes
from pathlib import Path
import random

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local CAPPO.EXE or DOS ZIP")
    parser.add_argument("library", type=Path, help="Native placement helper library")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if module[0x4C96:0x4C9E] != bytes.fromhex("fe4c067503e97f01"):
        raise ValueError("Unexpected CAPPO expiration entry")
    lib = ctypes.CDLL(str(args.library.resolve()))
    byte = ctypes.c_uint8
    ptr = ctypes.POINTER(byte)
    class StepRecord(ctypes.Structure):
        _fields_ = [("position", ctypes.c_uint16), ("state", byte), ("flags", byte)]

    class StepRecords(ctypes.Structure):
        _fields_ = [("code_1b", StepRecord * 4), ("code_50", StepRecord * 4), ("valid", byte)]

    expire = lib.captive_cappo_placement_expire_on_map
    expire.argtypes = [ptr, ptr, ctypes.c_size_t, ptr, ctypes.c_size_t,
                       ctypes.c_uint16, ctypes.POINTER(StepRecords)]
    expire.restype = ctypes.c_int
    image = (byte * len(module)).from_buffer_copy(module)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    cpu.mem_write(0x12340, b"\x3f\x1e")
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_ES, 0x1E3F), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    redraws = []
    def redraw(uc, address, size, data):
        redraws.append(address)
        uc.emu_stop()
    redraw_hook = cpu.hook_add(UC_HOOK_CODE, redraw, begin=0x17237, end=0x17237)
    rng = random.Random(44)
    count = 0
    for cell in (*range(0x14), *range(0x18, 0x1C), 0x2c, 0x2e):
        for flags in range(256):
            x, y = rng.randrange(1, 63), rng.randrange(1, 31)
            if flags < 8:
                x, y = ((0, 0), (63, 0), (0, 31), (63, 31),
                        (0, 15), (63, 15), (31, 0), (31, 31))[flags]
            record = bytearray((x, y, rng.randrange(0x67), rng.randrange(256),
                                rng.randrange(256), flags, 1, rng.randrange(256)))
            grid = bytearray(rng.randbytes(2048))
            grid[y * 64 + x] = cell | (rng.randrange(2) << 7)
            original, original_grid = bytes(record), bytes(grid)
            native = (byte * 8).from_buffer(record)
            cells = (byte * 2048).from_buffer(grid)
            steps = StepRecords()
            ctypes.memset(ctypes.byref(steps), 0xff, ctypes.sizeof(steps))
            steps.valid = 1
            if cell == 0x1b:
                position = (y << 8) | x
                for entry in steps.code_1b:
                    other = rng.randrange(65536)
                    entry.position = other if other != position else other ^ 1
                    entry.state = rng.randrange(256)
                    entry.flags = rng.randrange(256)
            mode = 3 if cell in (0x2c, 0x2e) else flags & 3
            if expire(native, image, len(module), cells, 2048, mode, ctypes.byref(steps)) != 1:
                raise ValueError("Native expiration deferred")
            for i, entry in enumerate(steps.code_1b):
                cpu.mem_write(0x1E3F0 + 0x5EA3 - 4 * i, bytes(entry))
            cpu.mem_write(0x1E3F0 + 0x8CFD, bytes((mode, 0)))
            cpu.mem_write(0x1E3F0 + 0x5EF5, original)
            cpu.mem_write(0x1E3F0 + 0x7CB3, original_grid)
            cpu.mem_write(0x9FFFC, b"\x00\x70")
            cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
            cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
            redraws.clear()
            cpu.emu_start(0x14C96, 0x17000, count=500)
            if redraws or cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                raise ValueError(f"CAPPO unexpected effect cell={cell:02x} flags={flags:02x} mode={mode} ip={cpu.reg_read(UC_X86_REG_IP):04x} redraw={redraws}")
            cpu.emu_start(0x15054, 0x1505E, count=30)
            if (bytes(cpu.mem_read(0x1E3F0 + 0x5EF5, 8)) != record or
                bytes(cpu.mem_read(0x1E3F0 + 0x7CB3, 2048)) != grid):
                raise ValueError("Expiration differs from CAPPO")
            count += 1
    draw_cells = (*range(0x14, 0x18), *range(0x1c, 0x1e),
                  *range(0x2a, 0x30), 0x33, *range(0x38, 0x60),
                  *range(0x62, 0x80))
    clear_cells = tuple(cell for family in (0x1e, 0x20, 0x24, 0x26, 0x28, 0x34, 0x36, 0x60)
                        for cell in (family, family + 1))
    draw_cells += clear_cells
    # Classify every remaining cell by the actual continuation. Stop before
    # effects that need live queue, passage or coordinate state.
    effects = []
    def effect(uc, address, size, data):
        effects.append(address)
        uc.emu_stop()
    hooks = [cpu.hook_add(UC_HOOK_CODE, effect, begin=address, end=address)
             for address in (0x171e6, 0x171fa)]
    classified = 0
    for cell in (c for c in range(128) if c != 0x1b):
        for mode in range(4):
            for marker in (0, 0x80):
                record = bytearray((4, 3, 0x22, 0x80, 0, 0, 1, 0))
                grid = bytearray(2048)
                grid[3 * 64 + 4] = cell | marker
                original, original_grid = bytes(record), bytes(grid)
                native = (byte * 8).from_buffer(record)
                cells = (byte * 2048).from_buffer(grid)
                steps = StepRecords()
                ctypes.memset(ctypes.byref(steps), 0xff, ctypes.sizeof(steps))
                steps.valid = 1
                result = expire(native, image, len(module), cells, 2048, mode,
                                ctypes.byref(steps))
                cpu.mem_write(0x1E3F0 + 0x8CFD, bytes((mode, 0)))
                cpu.mem_write(0x1E3F0 + 0x5EF5, original)
                cpu.mem_write(0x1E3F0 + 0x7CB3, original_grid)
                cpu.mem_write(0x9FFFC, b"\x00\x70")
                cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
                cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
                effects.clear()
                redraws.clear()
                cpu.emu_start(0x14C96, 0x17000, count=500)
                needs_effect = bool(effects or redraws)
                if needs_effect and cell in draw_cells:
                    expected = bytearray(original)
                    expected[0:2] = b"\xc0\xc0"
                    expected[6] = 0
                    expected_grid = bytearray(original_grid)
                    if cell in clear_cells:
                        expected_grid[3 * 64 + 4] &= 0xfe
                    if result != 1 or record != expected or grid != expected_grid:
                        raise ValueError(f"Redraw expiration differs: {cell:02x}/{mode}")
                elif needs_effect:
                    if result != 2 or bytes(record) != original or bytes(grid) != original_grid:
                        raise ValueError(f"Unresolved effect mutated state: {cell:02x}/{mode}")
                elif (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or result != 1 or
                      bytes(cpu.mem_read(0x1E3F0 + 0x5EF5, 8)) != record or
                      bytes(cpu.mem_read(0x1E3F0 + 0x7CB3, 2048)) != grid):
                    raise ValueError(f"Effect-free classification differs: {cell:02x}/{mode}")
                classified += 1
    for hook in hooks:
        cpu.hook_del(hook)
    cpu.hook_del(redraw_hook)
    redraw_cases = [(0x1b, i % 4, i & 1, 3) for i in range(64)]
    redraw_cases += [(cell, 0, marker, mode) for cell in draw_cells
                     for marker in (0, 0x80) for mode in range(4)]
    for index, (cell, slot, marker, mode) in enumerate(redraw_cases):
        record = bytearray((4, 3, rng.randrange(0x67), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256), 1, rng.randrange(256)))
        if (cell & 0x7e == 0x1e and record[2] == 0x59 or
            cell & 0x7e == 0x26 and record[2] in (0x1a, 0x5a)):
            record[2] = 0x22
        grid = bytearray(rng.randbytes(2048))
        grid[3 * 64 + 4] = cell | (0x80 if marker else 0)
        steps = StepRecords()
        ctypes.memset(ctypes.byref(steps), 0xff, ctypes.sizeof(steps))
        steps.valid = 1
        if cell == 0x1b:
            steps.code_1b[slot].position = 0x0304
        native = (byte * 8).from_buffer(record)
        cells = (byte * 2048).from_buffer(grid)
        original = bytes(record)
        original_grid = bytes(grid)
        original_steps = bytes(steps)
        if expire(native, image, len(module), cells, 2048, mode, ctypes.byref(steps)) != 1:
            raise ValueError("Native matching-position expiration did not complete")
        cpu.mem_write(0x1E3F0 + 0x8CFD, bytes((mode, 0)))
        cpu.mem_write(0x1E3F0 + 0x5EF5, original)
        cpu.mem_write(0x1E3F0 + 0x7CB3, original_grid)
        for i, entry in enumerate(steps.code_1b):
            cpu.mem_write(0x1E3F0 + 0x5EA3 - 4 * i, bytes(entry))
        for offset, value in ((0x6207, 0x100), (0x6209, 0xfc),
                              (0x620b, 0xffff), (0x620d, 0x8881)):
            cpu.mem_write(0x1E3F0 + offset, value.to_bytes(2, "little"))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_DS, 0x1E3F)
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
        cpu.emu_start(0x14C96, 0x17000, count=1000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("CAPPO matching position did not return")
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x173d1, 0x17000, count=3000)
        if (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or
            bytes(cpu.mem_read(0x1E3F0 + 0x5EF5, 8)) != record or
            bytes(cpu.mem_read(0x1E3F0 + 0x7CB3, 2048)) != grid or
            bytes(steps) != original_steps):
            raise ValueError(f"Redraw changed gameplay state: cell={cell:02x} mode={mode}")
    # The source-dependent 92D8 byte is consumed by CAPPO's drawing
    # state. Native rendering uses the live map instead of the DOS queue.
    for cell, source, expected_byte in ((0x1e, 0x59, 0x32), (0x26, 0x1a, 0x3c),
                                        (0x27, 0x5a, 0x3c)):
        record = bytearray((4, 3, source, 0, 0x12, 0, 1, 0))
        grid = bytearray(2048)
        grid[3 * 64 + 4] = cell
        original, original_grid = bytes(record), bytes(grid)
        native = (byte * 8).from_buffer(record)
        cells = (byte * 2048).from_buffer(grid)
        if expire(native, image, len(module), cells, 2048, 3, None) != 1:
            raise ValueError("Native special redraw did not complete")
        cpu.mem_write(0x1E3F0 + 0x5EF5, original)
        cpu.mem_write(0x1E3F0 + 0x7CB3, original_grid)
        for offset, value in ((0x6207, 0x100), (0x6209, 0xfc),
                              (0x620b, 0xffff), (0x620d, 0x8881)):
            cpu.mem_write(0x1E3F0 + offset, value.to_bytes(2, "little"))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
        cpu.emu_start(0x14C96, 0x17000, count=1000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000 or cpu.mem_read(0x1E3F0 + 0x92D8, 1)[0] != expected_byte:
            raise ValueError("CAPPO 92D8 effect differs")
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x173d1, 0x17000, count=3000)
        if (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or
            bytes(cpu.mem_read(0x1E3F0 + 0x5EF5, 8)) != record or
            bytes(cpu.mem_read(0x1E3F0 + 0x7CB3, 2048)) != grid):
            raise ValueError("CAPPO special redraw changed gameplay state")
    print(f"Floor-cell expirations compared={count}, classified={classified}, completed redraws={len(redraw_cases)}, differences=0")


if __name__ == "__main__":
    main()

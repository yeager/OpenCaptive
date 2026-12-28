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
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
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
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    redraws = []
    def redraw(uc, address, size, data):
        redraws.append(address)
        uc.emu_stop()
    cpu.hook_add(UC_HOOK_CODE, redraw, begin=0x17237, end=0x17237)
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
                if needs_effect:
                    if result != 2 or bytes(record) != original or bytes(grid) != original_grid:
                        raise ValueError(f"Unresolved effect mutated state: {cell:02x}/{mode}")
                elif (cpu.reg_read(UC_X86_REG_IP) != 0x7000 or result != 1 or
                      bytes(cpu.mem_read(0x1E3F0 + 0x5EF5, 8)) != record or
                      bytes(cpu.mem_read(0x1E3F0 + 0x7CB3, 2048)) != grid):
                    raise ValueError(f"Effect-free classification differs: {cell:02x}/{mode}")
                classified += 1
    for hook in hooks:
        cpu.hook_del(hook)
    for index in range(4):
        record = bytearray((4, 3, 0x22, 0, 0, 0, 1, 0))
        grid = bytearray(2048)
        grid[3 * 64 + 4] = 0x1b
        steps = StepRecords()
        ctypes.memset(ctypes.byref(steps), 0xff, ctypes.sizeof(steps))
        steps.valid = 1
        steps.code_1b[index].position = 0x0304
        native = (byte * 8).from_buffer(record)
        cells = (byte * 2048).from_buffer(grid)
        if expire(native, image, len(module), cells, 2048, 3, ctypes.byref(steps)) != 2:
            raise ValueError("Native matching-position expiration did not defer")
        cpu.mem_write(0x1E3F0 + 0x5EF5, bytes(record))
        cpu.mem_write(0x1E3F0 + 0x7CB3, bytes(grid))
        for i, entry in enumerate(steps.code_1b):
            cpu.mem_write(0x1E3F0 + 0x5EA3 - 4 * i, bytes(entry))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_DS, 0x1E3F)
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
        redraws.clear()
        cpu.emu_start(0x14C96, 0x17000, count=500)
        if not redraws:
            raise ValueError("CAPPO matching position did not reach redraw")
    print(f"Floor-cell expirations compared={count}, classified={classified}, matching redraws=4, differences=0")


if __name__ == "__main__":
    main()

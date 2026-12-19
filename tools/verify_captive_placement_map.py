#!/usr/bin/env python3
"""Compare map-dependent countdown updates with local CAPPO in Unicorn."""
import argparse
import ctypes
from pathlib import Path
import random

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("library", type=Path, help="shared build of captive_cappo_spawn_data.c")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    lib = ctypes.CDLL(str(args.library.resolve()))
    byte = ctypes.c_uint8
    ptr = ctypes.POINTER(byte)
    class StepRecord(ctypes.Structure):
        _fields_ = [("position", ctypes.c_uint16), ("state", byte), ("flags", byte)]

    class StepRecords(ctypes.Structure):
        _fields_ = [("code_1b", StepRecord * 4), ("code_50", StepRecord * 4), ("valid", byte)]

    expire = lib.captive_cappo_placement_expire_on_map
    expire.argtypes = [ptr, ptr, ctypes.c_size_t, ptr, ctypes.c_size_t, ctypes.c_uint16,
                       ctypes.POINTER(StepRecords)]
    expire.restype = ctypes.c_int
    mod = (byte * len(module)).from_buffer_copy(module)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    # Disable the A029 drawing path for source 70h.
    cpu.mem_write(0x1000E, b"\x00")
    # Relocate the data-segment immediate used by the position-record lookup.
    cpu.mem_write(0x12340, b"\x3f\x1e")
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    rng = random.Random(391)
    compared = 0
    movements = [0] * 4
    grid_end = 12000 + 4 * 128 * 3
    marker_end = grid_end + 2 * 256
    marked_end = marker_end + 2 * 256 * 3
    moving_end = marked_end + 3 * 4 * 128
    marked_source_end = moving_end + 512 + 1024
    marked_origin_end = marked_source_end + 3 * 4 * 256
    unmarked_destination_end = marked_origin_end + 3 * 4 * 128 * 2
    marked_destination_end = unmarked_destination_end + 3 * 4 * 128 * 2
    bank_end = marked_destination_end + 4 * 8 * 4 * 4
    for trial in range(bank_end + 4 * 8 * 4):
        record = bytearray((rng.randrange(1, 63), rng.randrange(1, 31), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256)))
        grid = bytearray(2048)
        origin = record[1] * 64 + record[0]
        grid[origin] = rng.randrange(256)
        mode = 3
        if 12000 <= trial < grid_end:
            case = trial - 12000
            mode = 1 + case // (4 * 128)
            direction = (case // 128) % 4
            record[5] = (record[5] & 0x3F) | (direction << 6)
        elif trial >= marker_end:
            case = trial - marker_end
            if trial < marked_end:
                mode = 1 + case // 512
                record[5] = case % 256
            else:
                case = trial - marked_end
                mode = 1 + case // 512
                direction = (case // 128) % 4
                table = 0x0E3F * 16 + 0x9C0C
                selector = next(i for i in range(16)
                                if module[table + 9 * direction + i] & 0x80)
                record[2], record[3], record[5], record[6] = (
                    0x69, 0x80, (direction << 6) | selector, 2)
        direction = record[5] >> 6
        delta = (-64, -1, 64, 1)[direction]
        if 12000 <= trial < grid_end:
            grid[origin + delta] = (trial - 12000) % 128
        elif trial >= marked_end:
            grid[origin + delta] = 0x80 | ((trial - marked_end) % 128)
        elif trial >= marker_end:
            grid[origin + delta] = 0x3C + ((trial - marker_end) // 256 % 2)
        else:
            grid[origin + delta] = rng.choice((*range(0x80), 0xA0, 0x38, 0x3A))
        if grid_end <= trial < marker_end:
            case = trial - grid_end
            record[0:3] = bytes((62, 3, 0x6D + case // 256))
            record[3] |= 0x80
            record[5] = case % 256
            origin = 3 * 64 + 62
            grid[origin] = 0xA0
        if moving_end <= trial < moving_end + 512:
            table = 0x0E3F * 16 + 0x9C0C
            flags = [f for f in range(256) if not f & 0x10 and
                     not module[table + 9 * (f >> 6) + (f & 15)] & 0x80]
            record[2], record[5], record[6] = 0x70, rng.choice(flags), rng.randrange(2, 256)
            grid[origin] &= 0x7F
        elif trial >= moving_end + 512:
            mode = 1 + trial % 3
            table = 0x0E3F * 16 + 0x9C0C
            direction = trial % 4
            selector = next(i for i in range(16)
                            if module[table + 9 * direction + i] & 0x80)
            record[2], record[5], record[6] = (
                0x70 if trial % 2 else 0x72, (direction << 6) | selector, rng.randrange(2, 256))
            delta = (-64, -1, 64, 1)[direction]
            grid[origin] &= 0x7F
            grid[origin + delta] = 0x22 | (trial & 1)
        if marked_source_end <= trial < marked_origin_end:
            # A marked origin with a 70h record whose high bit skips 8933.
            # Exercise each map offset, mode and nonmoving table selection.
            case = trial - marked_source_end
            mode = 1 + case // (4 * 256)
            direction = (case // 256) % 4
            offset = case % 256
            record[0], record[1] = offset % 64, 4 + offset // 64
            origin = record[1] * 64 + record[0]
            delta = (-64, -1, 64, 1)[direction]
            table = 0x0E3F * 16 + 0x9C0C
            selector = next(i for i in range(16)
                            if not module[table + 9 * direction + i] & 0x80)
            record[2], record[3], record[5], record[6] = (
                0x70, 0x80 | (offset & 0x7F), (direction << 6) | selector, 2)
            grid = bytearray(2048)
            grid[origin] = 0x80 | (offset & 0x7F)
        if marked_origin_end <= trial < marked_destination_end:
            # 985C is called for non-22h destinations with its recursion
            # guard clear. Compare the full continuation for both sources.
            marked_destination = trial >= unmarked_destination_end
            case = trial - (unmarked_destination_end if marked_destination else marked_origin_end)
            mode = 1 + case // (4 * 128 * 2)
            direction = (case // (128 * 2)) % 4
            destination = (case // 2) % 128
            delta = (-64, -1, 64, 1)[direction]
            table = 0x0E3F * 16 + 0x9C0C
            selector = next(i for i in range(16)
                            if module[table + 9 * direction + i] & 0x80)
            record[2], record[3], record[5], record[6] = (
                0x70 if case % 2 else 0x72, 0x80 if marked_destination else 0,
                (direction << 6) | selector, 4)
            grid = bytearray(2048)
            grid[origin] = 0x20
            grid[origin + delta] = destination | (0x80 if marked_destination else 0)
        if marked_destination_end <= trial < bank_end:
            case = trial - marked_destination_end
            direction = case // (8 * 4 * 4)
            destination = (0x40, 0x48, 0x50, 0x58, 0xC0, 0xC8, 0xD0, 0xD8)[
                (case // 16) % 8]
            delta = (-64, -1, 64, 1)[direction]
            table = 0x0E3F * 16 + 0x9C0C
            selector = next(i for i in range(16)
                            if module[table + 9 * direction + i] & 0x80)
            record[2], record[3], record[5], record[6] = (
                0x70, 0x80 if destination & 0x80 else 0, (direction << 6) | selector, 4)
            grid = bytearray(2048)
            grid[origin] = 0x20
            grid[origin + delta] = destination
        if trial >= bank_end:
            case = trial - bank_end
            direction = case // (8 * 4)
            source = (0x22, 0x60, 0x66, 0x67, 0x69, 0x6C, 0x70, 0x72)[(case // 4) % 8]
            destination = (0x40, 0x48, 0x50, 0x58)[case % 4]
            delta = (-64, -1, 64, 1)[direction]
            table = 0x0E3F * 16 + 0x9C0C
            selector = next(i for i in range(16)
                            if module[table + 9 * direction + i] & 0x80)
            record[2], record[3], record[5], record[6] = (
                source, 0, (direction << 6) | selector, 4)
            grid = bytearray(2048)
            grid[origin] = 0x20
            grid[origin + delta] = destination
        original = bytes(record)
        original_grid = bytes(grid)
        steps = StepRecords()
        steps.valid = 1
        target = ((origin + delta) // 64 << 8) | ((origin + delta) % 64)
        for bank in (steps.code_1b, steps.code_50):
            for entry in bank:
                entry.position = target if rng.randrange(4) == 0 else 0xFFFF
                entry.state = rng.randrange(4)
                entry.flags = 0
        if trial >= marked_destination_end:
            for entry in steps.code_50:
                entry.position, entry.state, entry.flags = 0xFFFF, 0, 0
            steps.code_50[(case // 4) % 4].position = target
            steps.code_50[(case // 4) % 4].state = case % 4
            steps.code_50[(case // 4) % 4].flags = destination & 15 | 0x10
        initial_steps = StepRecords.from_buffer_copy(bytes(steps))
        native = (byte * 8).from_buffer(record)
        cells = (byte * 2048).from_buffer(grid)
        # Compare only the newly supported branch, which previously deferred.
        old = lib.captive_cappo_placement_expire
        old.argtypes = [ptr]
        old.restype = ctypes.c_int
        probe = (byte * 8).from_buffer_copy(original)
        if old(probe) != 2 or expire(native, mod, len(module), cells, len(grid), mode,
                                     ctypes.byref(steps)) != 3:
            continue
        cpu.mem_write(0x1E3F0 + 0x8CFD, bytes((mode, 0)))
        cpu.mem_write(0x1E3F0 + 0x929B, b"\x00")
        for address, bank in ((0x5EA3, initial_steps.code_1b), (0x5EB3, initial_steps.code_50)):
            for i, entry in enumerate(bank):
                cpu.mem_write(0x1E3F0 + address - 4 * i, bytes(entry))
        cpu.mem_write(0x1E3F0 + 0x5EF5, original)
        cpu.mem_write(0x1E3F0 + 0x7CB3, original_grid)
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
        cpu.emu_start(0x14C96, 0x17000, count=1000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError(f"countdown entered an unexpected handler at trial {trial}, "
                             f"mode={mode}, destination={grid[origin + delta]:02x}, "
                             f"input={original.hex()}, origin={grid[origin]:02x}, "
                             f"ip={cpu.reg_read(UC_X86_REG_IP):04x}")
        cpu.emu_start(0x15054, 0x1505E, count=30)
        observed = bytes(cpu.mem_read(0x1E3F0 + 0x5EF5, 8))
        if observed != bytes(record):
            raise ValueError(f"map-dependent countdown differs from CAPPO at sample {compared}: "
                             f"input={original.hex()} native={record.hex()} oracle={observed.hex()} "
                             f"destination={original_grid[origin + delta]:02x} "
                             f"bank1={[hex(e.position) for e in steps.code_1b]} "
                             f"bank50={[(hex(e.position), e.state) for e in steps.code_50]}")
        observed_grid = bytes(cpu.mem_read(0x1E3F0 + 0x7CB3, 2048))
        if observed_grid != bytes(grid):
            raise ValueError(f"map-dependent countdown unexpectedly changed the map at trial {trial}: "
                             f"input={original.hex()} differences="
                             f"{[(i, a, b) for i, (a, b) in enumerate(zip(grid, observed_grid)) if a != b][:4]}")
        for address, bank in ((0x5EA3, steps.code_1b), (0x5EB3, steps.code_50)):
            for i, entry in enumerate(bank):
                if bytes(cpu.mem_read(0x1E3F0 + address - 4 * i, 4)) != bytes(entry):
                    raise ValueError("map-dependent countdown differs in position bank")
        if record[:2] != original[:2]:
            movements[direction] += 1
        compared += 1
    if not compared or not all(movements):
        raise ValueError("missing countdown or movement direction coverage")
    print(f"Map-dependent countdowns compared={compared}, movements={sum(movements)}, differences=0")


if __name__ == "__main__":
    main()

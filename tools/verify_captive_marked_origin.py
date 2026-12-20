#!/usr/bin/env python3
"""Compare marked origin and blocked destination passes with local CAPPO."""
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
    status_fn = lib.captive_spawn_step_status_mode
    status_fn.argtypes = [byte, byte, byte, ctypes.c_uint16, ctypes.c_uint16,
                          ctypes.c_void_p, ctypes.POINTER(byte)]
    status_fn.restype = ctypes.c_bool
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

    def compare(slots, grid, mode, trial, records=None):
        original, cursor, original_grid = bytes(slots.slots), slots.cursor, bytes(grid)
        original_bank = [bytes(r) for r in records.code_1b] if records is not None else None
        offset = ctypes.c_size_t()
        if not run(ctypes.byref(slots), 0, ctypes.byref(offset), image, len(module),
                   grid, 2048, mode, ctypes.byref(records) if records is not None else None, None):
            raise ValueError(f"Native pass deferred at {trial}")
        base = 0x1E3F0
        cpu.mem_write(base + 0x92C4, b"\x00")
        cpu.mem_write(base + 0x8CFD, mode.to_bytes(2, "little"))
        cpu.mem_write(base + 0x5EF5, original)
        cpu.mem_write(base + 0x5FF5, cursor.to_bytes(2, "little"))
        cpu.mem_write(base + 0x7CB3, original_grid)
        if records is not None:
            for i, record in enumerate(original_bank):
                cpu.mem_write(base + 0x5EA3 - 4 * i, record)
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x15042, 0x15063, count=50000)
        bank_matches = records is None or all(
            bytes(cpu.mem_read(base + 0x5EA3 - 4 * i, 4)) == bytes(record)
            for i, record in enumerate(records.code_1b))
        if (cpu.reg_read(UC_X86_REG_IP) != 0x5063 or
            bytes(cpu.mem_read(base + 0x5EF5, 256)) != bytes(slots.slots) or
            int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little") != slots.cursor or
            bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid) or not bank_matches):
            actual = bytes(cpu.mem_read(base + 0x5EF5, 256))
            expected = bytes(slots.slots)
            diff = [i for i in range(256) if actual[i] != expected[i]]
            raise ValueError(f"Marked placement pass differs at {trial}: "
                             f"slots={[(i, actual[i], expected[i]) for i in diff[:16]]}, "
                             f"last={actual[248:].hex()}/{expected[248:].hex()}, "
                             f"bank_matches={bank_matches}, "
                             f"bank={[(bytes(cpu.mem_read(base + 0x5EA3 - 4*i, 4)).hex(), bytes(r).hex()) for i,r in enumerate(records.code_1b)] if records is not None else []}, "
                             f"map={bytes(cpu.mem_read(base + 0x7CB3, 2048)) != bytes(grid)}")

    def make_slots(active, record):
        slots = Slots()
        for offset in range(0, 256, 8):
            entry = bytearray(rng.randbytes(8))
            entry[0] |= 0x80
            entry[1] = rng.randrange(256) if offset < active else rng.randrange(128)
            slots.slots[offset:offset + 8] = entry
        slots.slots[active:active + 8] = record
        slots.cursor = rng.randrange(32) * 8
        return slots

    for trial in range(768):
        mode, direction = 1 + trial % 3, (trial // 3) % 4
        selectors = [i for i in range(16) if not module[table + 9 * direction + i] & 0x80]
        selector = rng.choice(selectors)
        position = 254 + 256 * ((trial // 12) % 8)
        timer = (0, 2, 255)[trial % 3]
        record = bytes((position % 64, position // 64, 0x70, 0x81,
                        0, (direction << 6) | selector, timer, 0))
        grid = (byte * 2048)()
        grid[position] = 0x80 | (trial & 0x7F)
        compare(make_slots((trial // 24) % 32 * 8, record), grid, mode, trial)

    high_compared = 0
    for code in range(0x67, 0x100):
        for direction in range(4):
            for selector in range(16):
                if module[table + 9 * direction + selector] & 0x80:
                    continue
                position = 254 + 256 * ((code + selector) % 8)
                record = bytes((position % 64, position // 64, code, 0x81,
                                selector & 1, (direction << 6) | selector, 2, 0))
                grid = (byte * 2048)()
                grid[position] = 0xAB
                compare(make_slots(248, record), grid, 1 + code % 3,
                        f"high/{code:02x}/{direction}/{selector}")
                high_compared += 1

    compared = 0
    dx, dy = (0, -1, 0, 1), (-1, 0, 1, 0)
    for mode in range(1, 4):
        for direction in range(4):
            selectors = [i for i in range(16) if module[table + 9 * direction + i] & 0x80]
            for target in range(256):
                if target in (0x19, 0x1B):
                    continue
                x, y = 20 + dx[direction], 12 + dy[direction]
                status = byte()
                if not status_fn(0x20, target, direction, (y << 8) | x, mode,
                                 None, ctypes.byref(status)) or status.value != 0xFF:
                    continue
                for selector in selectors:
                    record = bytes((20, 12, 0x69, 0x81, 0,
                                    (direction << 6) | selector, 4, 0))
                    grid = (byte * 2048)()
                    grid[12 * 64 + 20] = 0x20
                    grid[y * 64 + x] = target
                    compare(make_slots(248, record), grid, mode, f"{mode}/{direction}/{target}/{selector}")
                    compared += 1
    fe_compared = 0
    for mode in range(1, 4):
        for direction in range(4):
            selectors = [i for i in range(16) if module[table + 9 * direction + i] & 0x80]
            for row in range(3, 32, 4):
                for selector in selectors:
                    x, y = 62 - dx[direction], row - dy[direction]
                    if not (0 <= x < 64 and 0 <= y < 32):
                        continue
                    record = bytes((x, y, 0x69, 0x81, 0,
                                    (direction << 6) | selector, 4, 0))
                    grid = (byte * 2048)()
                    grid[y * 64 + x] = 0x20
                    grid[row * 64 + 62] = 0xA0
                    compare(make_slots(248, record), grid, mode, f"FE/{mode}/{direction}/{row}/{selector}")
                    fe_compared += 1
    random_compared = 0
    for trial in range(4096):
        mode, direction = rng.randrange(1, 4), rng.randrange(4)
        origin, target = rng.randrange(256), rng.randrange(256)
        if target in (0x19, 0x1B):
            continue
        x, y = 20 + dx[direction], 12 + dy[direction]
        status = byte()
        if not status_fn(origin, target, direction, (y << 8) | x, mode,
                         None, ctypes.byref(status)) or status.value != 0xFF:
            continue
        selectors = [i for i in range(16) if module[table + 9 * direction + i] & 0x80]
        code = rng.choice((0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x70, 0x72))
        record = bytes((20, 12, code, rng.randrange(256), 0,
                        (direction << 6) | rng.choice(selectors), 4, 0))
        grid = (byte * 2048)()
        grid[12 * 64 + 20], grid[y * 64 + x] = origin, target
        compare(make_slots(248, record), grid, mode, f"random/{trial}")
        random_compared += 1
    low_blocked = 0
    for code in range(0x67):
        for mode in range(1, 4):
            for direction in range(4):
                x, y = 20 + dx[direction], 12 + dy[direction]
                status = byte()
                if not status_fn(0x02, 0x80, direction, (y << 8) | x, mode,
                                 None, ctypes.byref(status)) or status.value != 0xFF:
                    continue
                for selector in (0, 4, 9, 15):
                    if not module[table + 9 * direction + selector] & 0x80:
                        continue
                    for timer in (0, 2, 255):
                        record = bytes((20, 12, code, 0x81, 0,
                                        direction << 6 | selector, timer, 0))
                        grid = (byte * 2048)()
                        grid[12 * 64 + 20], grid[y * 64 + x] = 0x02, 0x80
                        compare(make_slots(248, record), grid, mode,
                                f"low-blocked/{code:02x}/{mode}/{direction}/{selector}/{timer}")
                        low_blocked += 1
    high_blocked = 0
    for code in (0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x70, 0x72):
        for mode in range(1, 4):
            for direction in range(4):
                x, y = 20 + dx[direction], 12 + dy[direction]
                status = byte()
                if not status_fn(0x20, 0x80, direction, (y << 8) | x, mode,
                                 None, ctypes.byref(status)) or status.value != 0xFF:
                    continue
                for selector in range(16):
                    if not module[table + 9 * direction + selector] & 0x80:
                        continue
                    for timer in (0, 2, 255):
                        record = bytes((20, 12, code, 0x81, 0,
                                        direction << 6 | selector, timer, 0))
                        grid = (byte * 2048)()
                        grid[12 * 64 + 20], grid[y * 64 + x] = 0x20, 0x80
                        compare(make_slots(248, record), grid, mode,
                                f"high-blocked/{code:02x}/{mode}/{direction}/{selector}/{timer}")
                        high_blocked += 1
    low_special = 0
    for code in (0x02, 0x60, 0x61, 0x66):
        for mode in range(1, 4):
            for direction in range(4):
                x, y = 20 + dx[direction], 12 + dy[direction]
                for selector in (0, 4, 9, 15):
                    if not module[table + 9 * direction + selector] & 0x80:
                        continue
                    for target in (0x19, 0x1B):
                        records = StepRecords()
                        ctypes.memset(ctypes.byref(records), 0xFF, ctypes.sizeof(records))
                        records.valid = 1
                        record = bytes((20, 12, code, 0x81, 0,
                            direction << 6 | 0x20 | selector, 4, 0))
                        grid = (byte * 2048)()
                        grid[12 * 64 + 20], grid[y * 64 + x] = 0x02, target
                        compare(make_slots(248, record), grid, mode,
                                f"low-special/{code:02x}/{mode}/{direction}/{selector}/{target}", records)
                        low_special += 1
    special_19 = 0
    for code in (0x69, 0x6C, 0x6D, 0x70, 0x72):
        for mode in range(1, 4):
            for direction in range(4):
                x, y = 20 + dx[direction], 12 + dy[direction]
                for selector in range(16):
                    if not module[table + 9 * direction + selector] & 0x80:
                        continue
                    for flag in (0, 0x20):
                        record = bytes((20, 12, code, 0x81, 0,
                            direction << 6 | flag | selector, 4, 0))
                        grid = (byte * 2048)()
                        grid[12 * 64 + 20], grid[y * 64 + x] = 0x20, 0x19
                        compare(make_slots(248, record), grid, mode,
                                f"special-19/{code:02x}/{mode}/{direction}/{selector}/{flag}")
                        special_19 += 1
    special_1b = 0
    for code in (0x69, 0x6C, 0x6D):
        for mode in range(1, 4):
            for direction in range(4):
                x, y = 20 + dx[direction], 12 + dy[direction]
                for selector in range(16):
                    if not module[table + 9 * direction + selector] & 0x80:
                        continue
                    for scenario in range(5):
                        records = StepRecords()
                        ctypes.memset(ctypes.byref(records), 0xFF, ctypes.sizeof(records))
                        records.valid = 1
                        if scenario in (1, 2):
                            records.code_1b[0].position = y << 8 | x
                            records.code_1b[0].state = scenario - 1
                        if scenario in (3, 4):
                            for i in range(4):
                                records.code_1b[i].position = 0x1020 + i
                                records.code_1b[i].state = 0
                            if scenario == 4:
                                row = y if selector == 4 else direction
                                records.code_1b[2].position = row << 8 | x
                        record = bytes((20, 12, code, 0x81, 0,
                            direction << 6 | 0x20 | selector, 4, 0))
                        grid = (byte * 2048)()
                        grid[12 * 64 + 20], grid[y * 64 + x] = 0x20, 0x1B
                        compare(make_slots(248, record), grid, mode,
                                f"special-1b/{code:02x}/{mode}/{direction}/{selector}/{scenario}", records)
                        special_1b += 1
    print(f"Marked origins=768, high records={high_compared}, blocked destinations={compared}, "
          f"marked FE destinations={fe_compared}, random blocked={random_compared}, "
          f"low blocked={low_blocked}, low special={low_special}, high blocked={high_blocked}, special 19h={special_19}, "
          f"special 1Bh={special_1b}, differences=0")


if __name__ == "__main__":
    main()

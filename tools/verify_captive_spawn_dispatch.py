#!/usr/bin/env python3
"""Compare the native proximity gate with local CAPPO instructions."""
import argparse
import ctypes as c
from itertools import product
from pathlib import Path
import random
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SI,
                              UC_X86_REG_DX, UC_X86_REG_IP, UC_X86_REG_BP,
                              UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_AX,
                              UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DI,
                              UC_X86_REG_FLAGS, UC_X86_REG_DX, UC_X86_REG_CX, UC_X86_REG_ES)


class Input(c.Structure):
    _fields_ = [("position", c.c_uint16), ("random_word", c.c_uint16),
                ("player_x", c.c_uint8), ("player_y", c.c_uint8),
                ("group_flags", c.c_uint8), ("candidate", c.c_uint8),
                ("candidate_table_byte", c.c_uint8), ("dispatch_state", c.c_uint8)]


class Result(c.Structure):
    _fields_ = [("boundary", c.c_int), ("direction", c.c_uint8),
                ("dispatch_state", c.c_uint8), ("check_direction_word", c.c_uint16)]


class RandomStep(c.Structure):
    _fields_ = [("random_word", c.c_uint16), ("rotated_word", c.c_uint16),
                ("direction_word", c.c_uint16), ("group_flags", c.c_uint8),
                ("check_position", c.c_bool)]


class PositionInput(c.Structure):
    _fields_ = [(name, c.c_uint8) for name in
                ("cell", "step_status", "group_header", "group_flags", "candidate",
                 "player_x", "player_y", "target_x", "target_y")] + [
                ("candidate_flags", c.c_uint16), ("dungeon_mode", c.c_uint16)]


class PositionResult(c.Structure):
    _fields_ = [("accepted", c.c_bool), ("group_flags", c.c_uint8),
                ("event_requested", c.c_bool)]


class Update(c.Structure):
    _fields_ = [("position", c.c_uint16), ("flags", c.c_uint8),
                ("timer", c.c_uint8), ("action", c.c_int)]


class Clock(c.Structure):
    _fields_ = [(name, c.c_uint16) for name in
                ("random_word", "rotated_word", "latched_word", "active_word", "mode_word")]


class PlacementSlots(c.Structure):
    _fields_ = [("slots", c.c_uint8 * 256), ("cursor", c.c_uint16)]


def compare_scan_initialization(module, library):
    begin = library.captive_spawn_dispatch_scan_begin
    begin.argtypes, begin.restype = [c.c_uint8], c.c_uint8
    reset = library.captive_cappo_placement_reset
    reset.argtypes, reset.restype = [c.POINTER(PlacementSlots), c.c_uint16], c.c_bool
    cs, ds = 0x1000, 0x1e3f
    for state in range(256):
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        cpu.mem_write(ds * 16 + 0x5d13, bytes((state,)))
        cpu.reg_write(UC_X86_REG_CS, cs)
        cpu.reg_write(UC_X86_REG_DS, ds)
        def hook(machine, address, _size, _user):
            if address == cs * 16 + 0x5071:
                machine.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x5063, 0, count=20)
        assert cpu.mem_read(ds * 16 + 0x5d13, 1)[0] == begin(state)
    slots = PlacementSlots()
    assert reset(c.byref(slots), 24)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(cs * 16, module)
    for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                       (UC_X86_REG_ES, ds)):
        cpu.reg_write(reg, value)
    def hook_reset(machine, address, _size, _user):
        if address == cs * 16 + 0x4c01:
            machine.emu_stop()
    cpu.hook_add(UC_HOOK_CODE, hook_reset)
    cpu.emu_start(cs * 16 + 0x4be3, 0, count=500)
    assert bytes(cpu.mem_read(ds * 16 + 0x5ef5, 256)) == bytes(slots.slots)


class Proximity(c.Structure):
    _fields_ = [("boundary", c.c_int), ("target", c.c_uint8),
                ("state", c.c_uint8), ("pending", c.c_uint8), ("flags", c.c_uint8)]


def compare_proximity(module, library):
    fn = library.captive_spawn_proximity_continue
    fn.argtypes = [c.c_int] + [c.c_uint8] * 5 + [c.c_uint16, c.c_uint8, c.c_uint8]
    fn.restype = Proximity
    cs, ds, si = 0x1000, 0x1e3f, 0x6a4f
    for boundary in (0x9571, 0x9597):
        for dx, dy in ((1, 1), (2, 4), (6, 6), (7, 1), (9, 0)):
            for mode in (0, 3):
                for flags in (8, 0x48, 0x1b):
                    for auxiliary in (0, 8, 24, 32, 56):
                        x, y = 20, 12
                        px, py = x - dx, y - dy
                        expected = fn(boundary, flags, x, y, px, py, mode, auxiliary, 1)
                        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                        cpu.mem_map(0, 0x100000)
                        cpu.mem_write(cs * 16, module)
                        base = ds * 16
                        cpu.mem_write(base + si + 5, bytes((flags,)))
                        cpu.mem_write(base + 0x8cfd, mode.to_bytes(2, "little"))
                        cpu.mem_write(base + 0x5d13, b"\x01")
                        cpu.mem_write(base + 0x84d3 + y * 64 + x, bytes((auxiliary,)))
                        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                            (UC_X86_REG_SI, si), (UC_X86_REG_CX, x | y << 8),
                            (UC_X86_REG_BX, dx | dy << 8), (UC_X86_REG_DX, flags & 3)):
                            cpu.reg_write(reg, value)
                        reached = []
                        def hook(machine, address, _size, _user):
                            offset = address - cs * 16
                            if offset in (0x9532, 0x95c2):
                                reached.append(offset)
                                machine.emu_stop()
                        cpu.hook_add(UC_HOOK_CODE, hook)
                        cpu.emu_start(cs * 16 + boundary, 0, count=200)
                        state = cpu.mem_read(base + 0x5d13, 1)[0]
                        pending = cpu.mem_read(base + 0x932c, 1)[0]
                        actual_flags = cpu.mem_read(base + si + 5, 1)[0]
                        target = cpu.reg_read(UC_X86_REG_BX) & 255 if reached and reached[0] == 0x9532 else flags & 3
                        if (not reached or (reached[0], state, pending, actual_flags, target) !=
                            (expected.boundary, expected.state, expected.pending, expected.flags, expected.target)):
                            raise AssertionError(f"proximity mismatch {boundary=:x} {dx=} {dy=} "
                                                 f"{mode=} {flags=:x} {auxiliary=} {reached=} "
                                                 f"actual={state,pending,actual_flags,target} "
                                                 f"expected={expected.state,expected.pending,expected.flags,expected.target}")


class DirectionChange(c.Structure):
    _fields_ = [("flags", c.c_uint8), ("timer", c.c_uint8), ("place", c.c_bool), ("update", c.c_bool)]


def compare_direction_change(module, library):
    fn = library.captive_spawn_direction_change
    fn.argtypes = [c.c_uint8, c.c_uint8, c.c_uint16, c.c_uint8, c.c_uint8, c.c_uint8, c.c_uint8]
    fn.restype = DirectionChange
    cs, ds, ss, sp, si = 0x1000, 0x1e3f, 0x8000, 0xff00, 0x6a4f
    for direction in range(4):
        for target in range(4):
            for high in (0, 8, 0x40, 0xfc):
                for random_word in (0, 0x40, 0x7d0, 0x7d1, 0xffff):
                    for table, pending in ((0, 0), (1, 0), (0, 255), (1, 255)):
                        flags = (high & 0xfc) | direction
                        expected = fn(flags, target, random_word, table, 19, 51, pending)
                        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                        cpu.mem_map(0, 0x100000)
                        cpu.mem_write(cs * 16, module)
                        base = ds * 16
                        cpu.mem_write(base + si + 5, bytes((flags, 19, 51)))
                        cpu.mem_write(base + 0x9308, random_word.to_bytes(2, "little"))
                        cpu.mem_write(base + 0x932c, bytes((pending,)))
                        cpu.mem_write(base + 0xa2cf + 7, bytes((table,)))
                        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                            (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp),
                            (UC_X86_REG_SI, si), (UC_X86_REG_AX, 7),
                            (UC_X86_REG_BX, target), (UC_X86_REG_DX, direction)):
                            cpu.reg_write(reg, value)
                        reached = []
                        def hook(machine, address, _size, _user):
                            offset = address - cs * 16
                            if offset in (0x99c5, 0x9666, 0x9610):
                                reached.append(offset)
                                machine.emu_stop()
                        cpu.hook_add(UC_HOOK_CODE, hook)
                        cpu.emu_start(cs * 16 + 0x9532, 0, count=200)
                        actual = bytes(cpu.mem_read(base + si + 5, 2))
                        if (not reached or actual != bytes((expected.flags, expected.timer))
                            or (reached[0] == 0x99c5) != expected.place
                            or (reached[0] == 0x9610) != expected.update):
                            raise AssertionError(f"direction mismatch {flags=}, {target=}, "
                                                 f"{random_word=}, {table=}, {actual=}")


class Special(c.Structure):
    _fields_ = [("position", c.c_uint16), ("flags", c.c_uint8),
                ("cell", c.c_uint8), ("action", c.c_int)]


def compare_special(module, library):
    fn = library.captive_spawn_special_begin
    fn.argtypes = [c.c_uint16, c.c_uint8, c.c_uint8, c.c_uint8]
    fn.restype = Special
    cs, ds, ss, sp, si = 0x1000, 0x1e3f, 0x8000, 0xff00, 0x6a4f
    for cell in range(256):
        for pending in (0, 1):
            flags, x, y = 0xff, 21, 12
            expected = fn(x | y << 8, flags, cell, pending)
            cpu = Uc(UC_ARCH_X86, UC_MODE_16)
            cpu.mem_map(0, 0x100000)
            cpu.mem_write(cs * 16, module)
            base = ds * 16
            cpu.mem_write(base + si, bytes((x, y, 0, 0, 0, flags, 0, 0)))
            cpu.mem_write(base + 0x7cb3 + y * 64 + x, bytes((cell,)))
            cpu.mem_write(base + 0x929b, bytes((pending,)))
            for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                               (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp),
                               (UC_X86_REG_SI, si)):
                cpu.reg_write(reg, value)
            reached = []
            def hook(machine, address, _size, _user):
                offset = address - cs * 16
                if offset in (0x9880, 0x9881):
                    reached.append(offset)
                    machine.emu_stop()
            cpu.hook_add(UC_HOOK_CODE, hook)
            cpu.emu_start(cs * 16 + 0x9853, 0, count=200)
            actual_position = int.from_bytes(cpu.mem_read(base + 0x5e95, 2), "little")
            actual_flags = cpu.mem_read(base + si + 5, 1)[0]
            actual_cell = cpu.mem_read(base + 0x7cb3 + y * 64 + x, 1)[0]
            action = 1 if cell & 0x7e == 0x22 else 2 if pending else 0
            if (not reached or reached[0] != (0x9880 if action == 0 else 0x9881)
                or (actual_position, actual_flags, actual_cell, action) !=
                   (expected.position, expected.flags, expected.cell, expected.action)):
                raise AssertionError(f"special mismatch for {cell=}, {pending=}")


def compare_scheduler(module, library):
    begin = library.captive_spawn_schedule_begin
    begin.argtypes, begin.restype = [c.POINTER(Clock)], None
    next_group = library.captive_spawn_schedule_next
    next_group.argtypes = [c.c_void_p, c.c_size_t, c.POINTER(c.c_size_t), c.POINTER(c.c_size_t)]
    next_group.restype = c.c_int
    rng = random.Random(9412)
    cs, ds, ss, sp = 0x1000, 0x1e3f, 0x8000, 0xff00
    # Execute the main-loop call sequence through the clock increment.
    # The intervening routines are outside this ordering probe.
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(cs * 16, module)
    for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                       (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp)):
        cpu.reg_write(reg, value)
    observed = []
    def observe_order(machine, address, _size, _user):
        offset = address - cs * 16
        if offset in (0x5035, 0x69fd, 0x643b):
            if offset == 0x5035:
                observed.append(int.from_bytes(machine.mem_read(ds * 16 + 0x5e8c, 2), "little"))
            stack = ss * 16 + machine.reg_read(UC_X86_REG_SP)
            target = int.from_bytes(machine.mem_read(stack, 2), "little")
            machine.reg_write(UC_X86_REG_SP, (machine.reg_read(UC_X86_REG_SP) + 2) & 0xffff)
            machine.reg_write(UC_X86_REG_IP, target)
        elif offset == 0x63db:
            machine.emu_stop()
    cpu.hook_add(UC_HOOK_CODE, observe_order)
    for mode in (0, 1, 2, 3, 0xffff):
        observed.clear()
        cpu.mem_write(ds * 16 + 0x5e8c, mode.to_bytes(2, "little"))
        cpu.mem_write(ds * 16 + 0x9918, b"\x00\x00")
        cpu.reg_write(UC_X86_REG_SP, sp)
        cpu.emu_start(cs * 16 + 0x42c6, 0, count=100)
        after = int.from_bytes(cpu.mem_read(ds * 16 + 0x5e8c, 2), "little")
        if observed != [mode] or after != (mode + 1) & 0xffff:
            raise AssertionError("Main-loop scan and clock ordering changed")
    print("Main-loop scan precedes clock increment in 5 cases")
    for case in range(1000):
        clock = Clock(*(rng.randrange(65536) for _ in range(5)))
        initial = Clock.from_buffer_copy(clock)
        begin(c.byref(clock))
        data = bytearray()
        for _ in range(rng.randrange(1, 17)):
            length = rng.randrange(2, 8) * 8
            row = bytearray(rng.randbytes(length))
            row[2:4] = length.to_bytes(2, "little")
            data.extend(row)
        data.extend(b"\x82\x88\x81\x88")
        original = bytes(data)
        buffer = (c.c_uint8 * len(data)).from_buffer(data)
        cursor, due = c.c_size_t(), c.c_size_t()
        scheduled = []
        while True:
            result = next_group(buffer, len(data), c.byref(cursor), c.byref(due))
            if result == 0:
                break
            if result != 1:
                raise AssertionError(f"Invalid native schedule {case}")
            scheduled.append(due.value)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        base = ds * 16
        cpu.mem_write(base + 0x6a4f, original)
        for offset, word in ((0x9308, initial.random_word), (0x930a, initial.rotated_word),
            (0x930e, initial.latched_word), (0x930c, initial.active_word),
            (0x5e8c, initial.mode_word)):
            cpu.mem_write(base + offset, word.to_bytes(2, "little"))
        cpu.mem_write(ss * 16 + sp, b"\x00\x01")
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                           (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp)):
            cpu.reg_write(reg, value)
        calls = []
        def hook(machine, address, _size, _user):
            offset = address - cs * 16
            if offset == 0x944e:
                calls.append(machine.reg_read(UC_X86_REG_SI) - 0x6a4f)
                machine.reg_write(UC_X86_REG_IP, 0x9451)
            elif offset == 0x100:
                machine.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x9412, 0, count=5000)
        actual_clock = tuple(int.from_bytes(cpu.mem_read(base + offset, 2), "little")
                             for offset in (0x9308, 0x930a, 0x930e, 0x930c))
        actual_data = bytes(cpu.mem_read(base + 0x6a4f, len(data)))
        if (actual_clock != (clock.random_word, clock.rotated_word, clock.latched_word,
                             clock.active_word) or actual_data != data or calls != scheduled):
            raise AssertionError(f"Scheduler mismatch {case}")
    print("1000 scheduler scans matched")


def compare_updates(module, library):
    fn = library.captive_spawn_update
    fn.argtypes = [c.c_uint16, c.c_uint16, c.c_uint8, c.c_uint8, c.c_uint8,
                   c.c_uint16, PositionResult]
    fn.restype = Update
    rng = random.Random(9610)
    cs, ds, si, source_ptr, target_ptr = 0x1000, 0x1e3f, 0x7000, 0x7200, 0x7201
    for case in range(4000):
        x, y = rng.randrange(63), rng.randrange(32)
        position, target = (y << 8) | x, (y << 8) | (x + 1)
        flags, timer, source, seed = rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.randrange(65536)
        accepted = rng.randrange(3) == 0
        event = not accepted and rng.randrange(3) == 0
        check = PositionResult(accepted, flags, event)
        direction = rng.randrange(4)
        expected = fn(position, target, timer, source, direction, seed, check)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        base = ds * 16
        cpu.mem_write(base + si, position.to_bytes(2, "little") + b"\x00\x00" +
                      bytes((0, flags, timer, source)))
        cpu.mem_write(base + source_ptr, b"\xa4\x24")
        cpu.mem_write(base + 0x8d69, source_ptr.to_bytes(2, "little"))
        cpu.mem_write(base + 0x9308, seed.to_bytes(2, "little"))
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
            (UC_X86_REG_SI, si), (UC_X86_REG_DI, target_ptr),
            (UC_X86_REG_CX, target if accepted else 0xfb2e if event else position),
            (UC_X86_REG_BX, y), (UC_X86_REG_DX, direction), (UC_X86_REG_FLAGS, 0x42 if accepted else 2)):
            cpu.reg_write(reg, value)
        def hook(machine, address, _size, _user):
            if address == cs * 16 + 0x9666:
                machine.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x9624, 0, count=100)
        group = bytes(cpu.mem_read(base + si, 8))
        markers = bytes(cpu.mem_read(base + source_ptr, 2))
        actual = (int.from_bytes(group[:2], "little"), group[5], group[6])
        if actual != (expected.position, expected.flags, expected.timer) or (
                accepted and markers != b"\x24\xa4") or (
                not accepted and markers != b"\xa4\x24"):
            raise AssertionError(f"Update mismatch {case}, actual={actual}, "
                                 f"expected={expected.position, expected.flags, expected.timer}")
    print("4000 group updates matched")


class StepRecord(c.Structure):
    _fields_ = [("position", c.c_uint16), ("state", c.c_uint8)]


class StepRecords(c.Structure):
    _fields_ = [("code_1b", StepRecord * 4), ("code_50", StepRecord * 4),
                ("valid", c.c_uint8)]


def compare_edge_steps(module, library):
    fn = library.captive_spawn_step_status
    fn.argtypes = [c.c_uint8, c.c_uint8, c.c_uint8, c.c_uint16,
                   c.POINTER(StepRecords), c.POINTER(c.c_uint8)]
    fn.restype = c.c_bool
    records = StepRecords()
    records.valid = 1
    assert module[0x0e3f * 16 + 0x1321] == 0
    cs, ds, ss, sp = 0x1000, 0x1e3f, 0x8000, 0xff00
    for direction, (x, y) in enumerate(((20, 0), (0, 15), (20, 31), (63, 15))):
        for source in range(256):
            dx, dy = ((0, -1), (-1, 0), (0, 1), (1, 0))[direction]
            target = ((y + dy) & 255) << 8 | ((x + dx) & 255)
            expected = c.c_uint8()
            assert fn(source, 0, direction, target, c.byref(records), c.byref(expected))
            cpu = Uc(UC_ARCH_X86, UC_MODE_16)
            cpu.mem_map(0, 0x100000)
            cpu.mem_write(cs * 16, module)
            cpu.mem_write(ds * 16 + 0x7cb3 + y * 64 + x, bytes((source,)))
            cpu.mem_write(ss * 16 + sp, b"\x00\x01")
            for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp),
                (UC_X86_REG_CX, x | y << 8), (UC_X86_REG_BX, y),
                (UC_X86_REG_DX, direction)):
                cpu.reg_write(reg, value)
            reached = []
            def hook(machine, address, _size, _user):
                if address == cs * 16 + 0x100:
                    reached.append(True)
                    machine.emu_stop()
            cpu.hook_add(UC_HOOK_CODE, hook)
            cpu.emu_start(cs * 16 + 0x6284, 0, count=200)
            actual = cpu.reg_read(UC_X86_REG_CX) >> 8
            if not reached or actual != expected.value:
                raise AssertionError(f"edge step mismatch {direction=} {source=} {actual=}")


def compare_steps(module, library):
    fn = library.captive_spawn_step_status_mode
    fn.argtypes = [c.c_uint8, c.c_uint8, c.c_uint8, c.c_uint16, c.c_uint16,
                   c.POINTER(StepRecords), c.POINTER(c.c_uint8)]
    fn.restype = c.c_bool
    rng = random.Random(6291)
    cs, ds, ss, sp = 0x1000, 0x0e3f, 0x8000, 0xff00
    # Include every orientation and live-marker state for iris cells. The
    # random sweep alone can miss the opened-iris approach seen in play.
    iris_cases = list(product((0x20, 0x22, 0x38, 0x3a, 0x4c, 0x60),
                              (0x44, 0x4c, 0xc4, 0xcc), range(4), range(4)))
    for case in range(10000 + len(iris_cases)):
        x, y = 20, 15
        direction = rng.randrange(4)
        if case >= 10000:
            direction = iris_cases[case - 10000][2]
        dx, dy = ((0, -1), (-1, 0), (0, 1), (1, 0))[direction]
        tx, ty = x + dx, y + dy
        position = (ty << 8) | tx
        source = rng.randrange(256)
        target = rng.choice((0x1b, rng.randrange(0x50, 0x60), rng.randrange(256)))
        records = StepRecords()
        records.valid = 1
        for bank in (records.code_1b, records.code_50):
            for record in bank:
                record.position = rng.choice((0xffff, position, rng.randrange(2048)))
                record.state = rng.randrange(256)
        mode = rng.choice((0, 1, 2, 3, 3))
        if case >= 10000:
            source, target, direction, mode = iris_cases[case - 10000]
        status = c.c_uint8()
        assert fn(source, target, direction, position, mode, c.byref(records), c.byref(status))
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        base = ds * 16
        source_ptr = 0x7cb3 + y * 64 + x
        target_ptr = 0x7cb3 + ty * 64 + tx
        cpu.mem_write(base + source_ptr, bytes((source,)))
        cpu.mem_write(base + target_ptr, bytes((target,)))
        cpu.mem_write(base + 0x8cfd, mode.to_bytes(2, "little"))
        for offset, bank in ((0x5ea3, records.code_1b), (0x5eb3, records.code_50)):
            for i, record in enumerate(bank):
                cpu.mem_write(base + offset - i * 4,
                              record.position.to_bytes(2, "little") + bytes((record.state,)))
        cpu.mem_write(ss * 16 + sp, b"\x00\x01")
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
            (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp), (UC_X86_REG_CX, x),
            (UC_X86_REG_BX, y), (UC_X86_REG_DX, direction), (UC_X86_REG_DI, source_ptr)):
            cpu.reg_write(reg, value)
        def hook(machine, address, _size, _user):
            if address == cs * 16 + 0x100:
                machine.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x6291, 0, count=500)
        actual = cpu.reg_read(UC_X86_REG_CX) >> 8
        if actual != status.value:
            raise AssertionError(f"Step mismatch {case}, source={source:#x}, "
                f"target={target:#x}, direction={direction}, actual={actual:#x}, "
                f"expected={status.value:#x}")
    print(f"10000 random and {len(iris_cases)} iris step statuses matched")


def compare_positions(module, library):
    fn = library.captive_spawn_position_result
    fn.argtypes, fn.restype = [c.POINTER(PositionInput)], PositionResult
    rng = random.Random(978)
    cs, ds, si, di, ss, sp = 0x1000, 0x1e3f, 0x7000, 0x7200, 0x8000, 0xff00
    statuses = (0, 0, 1, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff)
    for case in range(6000):
        x, y = rng.randrange(64), rng.randrange(32)
        px, py = (x, y) if rng.randrange(2) else (rng.randrange(64), rng.randrange(32))
        value = PositionInput(rng.choice((0x1b, 0x22, 0x23, rng.randrange(256))),
            rng.choice(statuses), rng.randrange(256), rng.randrange(256),
            rng.choice((6, 8, 7)), px, py, x, y,
            rng.choice((0, 0x100, 0x200, 0x1000, 0x2000, rng.randrange(65536))),
            rng.choice((0, 3)))
        expected = fn(c.byref(value))
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        base = ds * 16
        cpu.mem_write(base + si + 4, bytes((value.group_header, value.group_flags)))
        cpu.mem_write(base + si + 8, bytes((value.candidate,)))
        cpu.mem_write(base + di, bytes((value.cell,)))
        cpu.mem_write(base + 0x5e80, bytes((px,)))
        cpu.mem_write(base + 0x5e82, bytes((py,)))
        cpu.mem_write(base + 0x8cfd, value.dungeon_mode.to_bytes(2, "little"))
        cpu.mem_write(base + 0xa227 + 2 * value.candidate,
                      value.candidate_flags.to_bytes(2, "little"))
        cpu.mem_write(ss * 16 + sp, b"\x00\x01")
        for reg, v in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                       (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp),
                       (UC_X86_REG_SI, si), (UC_X86_REG_DI, di),
                       (UC_X86_REG_CX, (value.step_status << 8) | x),
                       (UC_X86_REG_BX, y)):
            cpu.reg_write(reg, v)
        events = []
        def hook(machine, address, _size, _user):
            if address == cs * 16 + 0x9849:
                events.append(True)
            if address == cs * 16 + 0x100:
                machine.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x978b, 0, count=100)
        accepted = bool(cpu.reg_read(UC_X86_REG_FLAGS) & 0x40)
        flags = cpu.mem_read(base + si + 5, 1)[0]
        if (accepted, flags, bool(events)) != (expected.accepted, expected.group_flags,
                                               expected.event_requested):
            raise AssertionError(f"Position mismatch {case}, cell={value.cell:#x}, "
                f"status={value.step_status:#x}, kind={value.candidate_flags:#x}, "
                f"actual={accepted, flags}, expected={expected.accepted, expected.group_flags}")
    print("6000 position results matched")


def compare_random_steps(module, library):
    fn = library.captive_spawn_random_step
    fn.argtypes = [c.c_uint16, c.c_uint8, c.c_uint8]
    fn.restype = RandomStep
    rng = random.Random(95)
    cs, ds, si, ss, sp = 0x1000, 0x1e3f, 0x7000, 0x8000, 0xff00
    for case in range(2000):
        seed, flags, direction = rng.randrange(65536), rng.randrange(256), rng.randrange(4)
        expected = fn(seed, flags, direction)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        base = ds * 16
        cpu.mem_write(base + si + 5, bytes((flags,)))
        cpu.mem_write(base + 0x9308, seed.to_bytes(2, "little"))
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                           (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp),
                           (UC_X86_REG_SI, si), (UC_X86_REG_DX, direction)):
            cpu.reg_write(reg, value)
        reached = []
        def hook(machine, address, _size, _user):
            if address - cs * 16 in (0x95f7, 0x9610):
                reached.append(address - cs * 16)
                machine.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x95c2, 0, count=100)
        actual_seed = int.from_bytes(cpu.mem_read(base + 0x9308, 2), "little")
        actual_flags = cpu.mem_read(base + si + 5, 1)[0]
        if (not reached or actual_seed != expected.random_word or
                actual_flags != expected.group_flags or
                cpu.reg_read(UC_X86_REG_AX) != expected.rotated_word or
                (reached[0] == 0x95f7) != expected.check_position or
                (expected.check_position and cpu.reg_read(UC_X86_REG_DX) != expected.direction_word)):
            raise AssertionError(f"Random step mismatch in case {case}")
    print("2000 random dispatch steps matched")


def compare_selectors(module, library):
    fn = library.captive_cappo_spawn_prepare_selectors
    fn.argtypes = [c.c_uint8, c.c_void_p, c.c_size_t, c.POINTER(c.c_uint16)]
    fn.restype = c.c_bool
    rng = random.Random(972)
    cs, ds, si, ss, sp = 0x1000, 0x1e3f, 0x7000, 0x8000, 0xff00
    for case in range(1000):
        count = rng.randrange(1, 25)
        flags, seed = rng.randrange(256), rng.randrange(65536)
        initial = rng.randbytes(count * 8)
        data = c.create_string_buffer(initial, len(initial))
        random_word = c.c_uint16(seed)
        assert fn(flags, data, count, c.byref(random_word))
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        base = ds * 16
        cpu.mem_write(base + si + 5, bytes((flags,)))
        cpu.mem_write(base + si + 8, initial)
        cpu.mem_write(base + 0x8d8b, seed.to_bytes(2, "little"))
        cpu.mem_write(ss * 16 + sp, b"\x00\x01")
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                           (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp),
                           (UC_X86_REG_SI, si), (UC_X86_REG_BP, (count + 1) * 8)):
            cpu.reg_write(reg, value)
        def hook(machine, address, _size, _user):
            if address == cs * 16 + 0x100:
                machine.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x972d, 0, count=1000)
        actual = bytes(cpu.mem_read(base + si + 8, len(initial)))
        actual_seed = int.from_bytes(cpu.mem_read(base + 0x8d8b, 2), "little")
        if (actual, actual_seed) != (data.raw, random_word.value):
            raise AssertionError(f"Selector mismatch in case {case}, flags={flags:#x}, "
                                 f"seed={actual_seed:#x}/{random_word.value:#x}, "
                                 f"first difference={next((i for i, (a, b) in enumerate(zip(actual, data.raw)) if a != b), None)}")
    print("1000 selector updates matched")


def compare_finish_group(module, library):
    fn = library.captive_cappo_spawn_finish_group
    fn.argtypes = [c.c_void_p, c.c_size_t, c.c_void_p, c.c_size_t,
                   c.c_uint8, c.c_uint16]
    fn.restype = c.c_bool
    rng = random.Random(9666)
    mod = c.create_string_buffer(module)
    cs, ds, si, ss, sp = 0x1000, 0x1e3f, 0x7000, 0x8000, 0xff00
    for case in range(2500):
        size = rng.choice((16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96))
        initial = bytearray(rng.randbytes(size))
        initial[2:4] = size.to_bytes(2, "little")
        initial[5] |= 4
        direction = rng.randrange(4)
        seed = rng.choice((rng.randrange(65536), rng.randrange(0xafc9)))
        data = c.create_string_buffer(bytes(initial), size)
        assert fn(mod, len(module), data, size, direction, seed)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        base = ds * 16
        cpu.mem_write(base + si, bytes(initial))
        cpu.mem_write(base + 0x9308, seed.to_bytes(2, "little"))
        cpu.mem_write(ss * 16 + sp, b"\x00\x01")
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                           (UC_X86_REG_SS, ss), (UC_X86_REG_SP, sp),
                           (UC_X86_REG_SI, si), (UC_X86_REG_BP, size),
                           (UC_X86_REG_DX, direction)):
            cpu.reg_write(reg, value)
        def hook(machine, address, _size, _user):
            if address == cs * 16 + 0x100:
                machine.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x9666, 0, count=2000)
        actual = bytes(cpu.mem_read(base + si, size))
        if actual != data.raw:
            raise AssertionError(f"Finish group {case}: size={size}, direction={direction}, "
                                 f"seed={seed:#x}, initial={initial.hex()}, "
                                 f"actual={actual.hex()}, native={data.raw.hex()}")
    print("2500 group continuations matched")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("module", type=Path, help="Local unpacked CAPPO load module")
    args = parser.parse_args()
    module = args.module.read_bytes()
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        library = Path(tmp) / "dispatch.so"
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(root / "src/data/captive_spawn_dispatch.c"),
                        str(root / "src/data/captive_cappo_spawn_data.c"),
                        "-o", str(library)], check=True)
        native = c.CDLL(str(library))
        compare_finish_group(module, native)
        compare_selectors(module, native)
        compare_random_steps(module, native)
        compare_positions(module, native)
        compare_steps(module, native)
        compare_edge_steps(module, native)
        compare_updates(module, native)
        compare_scheduler(module, native)
        compare_scan_initialization(module, native)
        compare_special(module, native)
        compare_direction_change(module, native)
        compare_proximity(module, native)
        fn = native.captive_spawn_dispatch_gate
        fn.argtypes, fn.restype = [c.POINTER(Input)], Result
        rng = random.Random(9463)
        boundaries = (0x9853, 0x95c2, 0x9571, 0x9597, 0x9532, 0x9610, 0x951f)
        seen = set()
        for case in range(5000):
            x, y = rng.randrange(64), rng.randrange(32)
            px = (x + rng.choice((0, 0, 0, -8, -3, -1, 1, 2, 6, 8))) & 255
            py = (y + rng.choice((0, 0, 0, -8, -3, -1, 1, 2, 6, 8))) & 255
            flags = rng.randrange(256)
            candidate = rng.choice((6, 8, rng.randrange(64)))
            table = rng.choice((0, 0, 1))
            state = rng.randrange(4)
            value = Input(x | y << 8, rng.randrange(65536), px, py,
                          flags, candidate, table, state)
            expected = fn(c.byref(value))
            cpu = Uc(UC_ARCH_X86, UC_MODE_16)
            cpu.mem_map(0, 0x100000)
            cs, ds, si = 0x1000, 0x1e3f, 0x7000
            cpu.mem_write(cs * 16, module)
            base = ds * 16
            cpu.mem_write(base + si, bytes((x, y, 0, 0, 0, flags, 0, 0, candidate)))
            cpu.mem_write(base + 0x5e80, bytes((px,)))
            cpu.mem_write(base + 0x5e82, bytes((py,)))
            cpu.mem_write(base + 0x9308, value.random_word.to_bytes(2, "little"))
            cpu.mem_write(base + 0x5d13, bytes((state,)))
            cpu.mem_write(base + 0xa2cf + candidate, bytes((table,)))
            for reg, v in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                           (UC_X86_REG_SI, si), (UC_X86_REG_DX, flags)):
                cpu.reg_write(reg, v)
            reached = []
            visited = []

            def hook(machine, address, _size, _user):
                offset = address - cs * 16
                visited.append(offset)
                if offset == 0x9478:
                    machine.reg_write(UC_X86_REG_IP, 0x947b)
                    return
                if offset in boundaries:
                    reached.append(offset)
                    machine.emu_stop()

            cpu.hook_add(UC_HOOK_CODE, hook)
            # Start after the header exchange, bypassing 972D, which preserves DX.
            cpu.emu_start(cs * 16 + 0x946d, 0, count=500)
            actual_state = cpu.mem_read(base + 0x5d13, 1)[0]
            if not reached or (reached[0], actual_state) != (expected.boundary, expected.dispatch_state):
                raise AssertionError(f"case {case}: {reached}, {actual_state} != "
                                     f"{expected.boundary:#x}, {expected.dispatch_state}; "
                                     f"flags={flags:#x}, xy={x,y}, player={px,py}, "
                                     f"candidate={candidate}, table={table}, random={value.random_word:#x}, "
                                     f"trace={[hex(x) for x in visited[-12:]]}")
            seen.add(reached[0])
        if seen != set(boundaries):
            raise AssertionError(f"Missing boundaries {set(boundaries) - seen}")
        print(f"5000 dispatch cases matched, {len(seen)} boundaries")


if __name__ == "__main__":
    main()

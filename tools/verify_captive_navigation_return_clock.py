#!/usr/bin/env python3
"""Compare return-animation timing with local CAPPO instructions using Unicorn."""
import argparse
import ctypes as c
from pathlib import Path
import random
import struct

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


class Clock(c.Structure):
    _fields_ = [("phase", c.c_uint16), ("countdown", c.c_uint16)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_AX,
                                   UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_SI,
                                   UC_X86_REG_CX)

    image = unpack_lzexe(read_dos_executable(args.cappo_exe, "CAPPO.EXE"))
    if image[0x4610:0x4613] != bytes.fromhex("a11e93"):
        raise ValueError("unexpected CAPPO return clock")
    tick = c.CDLL(str(args.native_library.resolve())).captive_navigation_return_tick
    tick.argtypes = [c.POINTER(Clock), c.POINTER(c.c_uint16)]
    tick.restype = c.c_int
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, image[:0x10000])
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    boundaries = {0x462e: 1, 0x46b3: 2, 0x46dd: 3,
                  0x4621: 0, 0x46cb: 0, 0x46f3: 0}
    reached = []

    def stop(uc, address, size, _):
        offset = address - 0x10000
        if offset in boundaries:
            reached.append((boundaries[offset], uc.reg_read(UC_X86_REG_AX)))
            uc.emu_stop()

    hook = cpu.hook_add(UC_HOOK_CODE, stop)
    rng = random.Random(0x4610)
    cases = [(phase, count) for phase in range(6) for count in range(520)]
    cases += [(rng.randrange(65536), rng.randrange(65536)) for _ in range(1000)]
    cases += [(phase, count) for phase in (1, 2, 4) for count in (65534, 65535)]
    for phase, count in cases:
        clock, frame = Clock(phase, count), c.c_uint16()
        result = tick(c.byref(clock), c.byref(frame))
        cpu.mem_write(0x3931e, struct.pack("<H", phase))
        cpu.mem_write(0x3931c, struct.pack("<H", count))
        reached.clear()
        cpu.emu_start(0x14610, 0, count=100)
        if len(reached) != 1:
            raise AssertionError((phase, count, "missing boundary"))
        expected, ax = reached[0]
        actual_phase = int.from_bytes(cpu.mem_read(0x3931e, 2), "little")
        actual_count = int.from_bytes(cpu.mem_read(0x3931c, 2), "little")
        if (result, clock.phase, clock.countdown) != (expected, actual_phase, actual_count) or (
                result == 2 and frame.value != ax):
            raise AssertionError((phase, count, result, clock.phase, clock.countdown,
                                  frame.value, expected, actual_phase, actual_count, ax))
    cpu.hook_del(hook)
    entry_map = c.CDLL(str(args.native_library.resolve())).captive_navigation_return_entry_map
    entry_map.argtypes = [c.POINTER(c.c_uint8), c.c_size_t, c.c_uint16]
    entry_map.restype = c.c_bool
    cpu.reg_write(UC_X86_REG_SS, 0x8000)
    cpu.reg_write(UC_X86_REG_SP, 0xfffe)
    # Rendering is external to this map-only comparison.
    cpu.mem_write(0x198e3, b"\xc3")
    finished = []

    def stop_after_map(uc, address, size, _):
        if address == 0x14689:
            finished.append(True)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop_after_map)
    values = (0x1b, 0x28, 0x29, 0x48, 0x4b, 0x40, 0x43, 0x00, 0x7f)
    for i in range(100):
        target = ((i % 32) << 8) | (i % 64)
        raw = bytes(rng.choice(values) | (rng.randrange(2) << 7) for _ in range(2048))
        native = (c.c_uint8 * 2048).from_buffer_copy(raw)
        assert entry_map(native, len(native), target)
        cpu.mem_write(0x37cb3, raw)
        cpu.mem_write(0x3931a, struct.pack("<H", target))
        cpu.reg_write(UC_X86_REG_SP, 0xfffe)
        finished.clear()
        cpu.emu_start(0x1462e, 0, count=50000)
        if not finished or bytes(cpu.mem_read(0x37cb3, 2048)) != bytes(native):
            raise AssertionError(("entry map mismatch", target))
    step = c.CDLL(str(args.native_library.resolve())).captive_navigation_return_map_step
    step.argtypes = [c.POINTER(c.c_uint8), c.c_size_t, c.POINTER(c.c_uint8), c.c_size_t,
                     c.POINTER(c.c_uint16), c.POINTER(c.c_uint8),
                     c.POINTER(c.c_uint16), c.POINTER(c.c_uint16)]
    step.restype = c.c_int
    step_boundary = []

    def stop_after_step(uc, address, size, _):
        if address in (0x14733, 0x146f3):
            step_boundary.append(address)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop_after_step)
    checked = 0
    for i in range(1000):
        x, y = rng.randrange(64), rng.randrange(32)
        if i < 128:
            x, y = i % 64, (i // 4) % 32
        pos = c.c_uint16((y << 8) | x)
        raw = bytes(rng.randrange(256) for _ in range(2048))
        aux = bytearray(rng.randrange(256) for _ in range(2080))
        aux[y * 64 + x + 32] = i % 8
        directions = (c.c_uint16 * 12)(*(rng.choice((0xffff, 0, 1)) for _ in range(12)))
        quadrant = (c.c_uint8 * 16)(*(rng.randrange(2, 5) for _ in range(16)))
        special = (c.c_uint16 * 8)(*(rng.choice((0xffff, 0, 1)) for _ in range(8)))
        native = (c.c_uint8 * 2048).from_buffer_copy(raw)
        native_aux = (c.c_uint8 * 2080).from_buffer_copy(aux)
        result = step(native, 2048, native_aux, 2080, directions, quadrant, special, c.byref(pos))
        if result == 0:  # A raw write would leave the supplied map.
            continue
        cpu.mem_write(0x37cb3, raw)
        cpu.mem_write(0x384b3, bytes(aux))
        cpu.mem_write(0x35e18, bytes(directions))
        cpu.mem_write(0x37c8f, bytes(quadrant))
        cpu.mem_write(0x37c9f, bytes(special))
        cpu.mem_write(0x3931a, struct.pack("<H", (y << 8) | x))
        cpu.reg_write(UC_X86_REG_SP, 0xfffe)
        step_boundary.clear()
        cpu.emu_start(0x146dd, 0, count=500)
        expected = 1 if step_boundary == [0x14733] else 2 if step_boundary == [0x146f3] else 0
        actual_pos = int.from_bytes(cpu.mem_read(0x3931a, 2), "little")
        if result != expected or pos.value != actual_pos or bytes(native) != bytes(cpu.mem_read(0x37cb3, 2048)):
            raise AssertionError(("map step", i, result, expected, pos.value, actual_pos))
        checked += 1
    view_open = c.CDLL(str(args.native_library.resolve())).captive_navigation_return_view_open
    view_open.argtypes = [c.POINTER(c.c_uint8), c.c_size_t, c.c_uint16, c.POINTER(c.c_bool)]
    view_open.restype = c.c_bool
    # Drawing and interaction callbacks are external to the cell mutation.
    cpu.mem_write(0x19881, b"\xc3")
    cpu.mem_write(0x16ea3, b"\xc3")
    view_boundary = []

    def stop_after_view(uc, address, size, _):
        if address in (0x19878, 0x19880):
            view_boundary.append(address)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop_after_view)
    for code in range(256):
        x, y = rng.randrange(64), rng.randrange(32)
        raw = bytearray(rng.randrange(256) for _ in range(2048))
        raw[y * 64 + x] = code
        native = (c.c_uint8 * 2048).from_buffer_copy(raw)
        opened = c.c_bool()
        assert view_open(native, 2048, (y << 8) | x, c.byref(opened))
        cpu.mem_write(0x37cb3, bytes(raw))
        cpu.mem_write(0x35e95, struct.pack("<H", (y << 8) | x))
        cpu.mem_write(0x3929b, b"\x00")
        cpu.reg_write(UC_X86_REG_SI, 0x5e95)
        cpu.reg_write(UC_X86_REG_SP, 0xfffe)
        view_boundary.clear()
        cpu.emu_start(0x1985c, 0, count=100)
        if view_boundary != [0x19878 if opened.value else 0x19880] or \
                bytes(native) != bytes(cpu.mem_read(0x37cb3, 2048)):
            raise AssertionError(("return view cell", code, view_boundary, opened.value))
    # Start at the command-area dispatcher with the selected cell in CH.
    # The caller has already masked the cell's high bit at 6F5C.
    start = c.CDLL(str(args.native_library.resolve())).captive_navigation_return_start
    start.argtypes = [c.POINTER(Clock), c.c_uint16, c.c_uint8, c.c_int, c.c_int, c.c_uint8]
    start.restype = c.c_bool
    # The command-zero hover callback and the sound callback are external.
    cpu.mem_write(0x17541, bytes.fromhex("b8008009c0c3"))
    cpu.mem_write(0x1a081, b"\xc3")
    dispatch_boundary = []

    other_dispatch = {0x16ff6, 0x1700d, 0x1700e, 0x17761, 0x17024, 0x1709d,
                      0x170ae, 0x170da, 0x17855, 0x17811, 0x17895, 0x176fb}

    def stop_after_dispatch(uc, address, size, _):
        if address in other_dispatch or address == 0x17163:
            dispatch_boundary.append(address)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop_after_dispatch)
    dispatch_cases = [(cell, phase, command, x, y)
                      for cell in range(256) for phase, command, x, y in (
                          (3, 0x1b, 82, 93), (3, 0x1b, 124, 118),
                          (2, 0x1b, 82, 93), (3, 0x1b, 81, 93),
                          (3, 0x1b, 125, 93), (3, 0x1b, 82, 92),
                          (3, 0x1b, 82, 119), (3, 0, 82, 93))]
    for cell, phase, command, x, y in dispatch_cases:
        clock = Clock(7, 88)
        accepted = start(c.byref(clock), phase, command, x, y, cell)
        cpu.mem_write(0x38cfd, struct.pack("<H", phase))
        cpu.mem_write(0x392cf, bytes([command]))
        cpu.mem_write(0x392ce, bytes([0x55]))
        cpu.mem_write(0x392d0, bytes([0x34, 0x12]))
        cpu.mem_write(0x392fa, struct.pack("<HH", x, y))
        cpu.mem_write(0x35e95, struct.pack("<H", 0x1234))
        cpu.mem_write(0x3931a, struct.pack("<HHH", 0x4321, 88, 7))
        cpu.reg_write(UC_X86_REG_CX, (cell & 0x7f) << 8)
        cpu.reg_write(UC_X86_REG_SP, 0xfffe)
        dispatch_boundary.clear()
        cpu.emu_start(0x16f7d, 0, count=100)
        expected = dispatch_boundary == [0x17163]
        position, countdown, phase_out = struct.unpack("<HHH", cpu.mem_read(0x3931a, 6))
        if (len(dispatch_boundary) != 1 or accepted != expected or
                (clock.phase, clock.countdown) != (phase_out, countdown) or
                position != (0x1234 if accepted else 0x4321)):
            raise AssertionError(("return dispatch", cell, phase, command, x, y,
                                  accepted, dispatch_boundary, clock.phase, clock.countdown,
                                  position, phase_out, countdown))
    # Execute the caller as well. CAPPO's facing order is north, west,
    # south, east. 6F53 selects the adjacent cell through 2AAD and 2A8B.
    target_for = c.CDLL(str(args.native_library.resolve())).captive_navigation_return_target
    target_for.argtypes = [c.c_int, c.c_int, c.c_uint, c.POINTER(c.c_uint16)]
    target_for.restype = c.c_bool
    selection_cases = 0
    for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
        x, y = 20 + direction, 12
        native_target = c.c_uint16()
        assert target_for(x, y, (-direction) & 3, c.byref(native_target))
        target = native_target.value
        offset = (target >> 8) * 64 + (target & 255)
        for cell in range(256):
            clock = Clock(7, 88)
            accepted = start(c.byref(clock), 3, 0x1b, 82, 93, cell)
            cpu.mem_write(0x35e80, struct.pack("<HHH", x, y, direction))
            cpu.mem_write(0x37cb3 + offset, bytes([cell]))
            cpu.mem_write(0x38cfd, struct.pack("<H", 3))
            cpu.mem_write(0x392cf, bytes([0x1b]))
            cpu.mem_write(0x392ce, bytes([0x55]))
            cpu.mem_write(0x392d0, bytes([0x34, 0x12]))
            cpu.mem_write(0x392fa, struct.pack("<HH", 82, 93))
            cpu.mem_write(0x3931a, struct.pack("<HHH", 0x4321, 88, 7))
            cpu.reg_write(UC_X86_REG_SP, 0xfffe)
            dispatch_boundary.clear()
            cpu.emu_start(0x16f53, 0, count=150)
            position, countdown, phase_out = struct.unpack("<HHH", cpu.mem_read(0x3931a, 6))
            selected = int.from_bytes(cpu.mem_read(0x35e95, 2), "little")
            if (len(dispatch_boundary) != 1 or accepted != (dispatch_boundary == [0x17163]) or
                    selected != target or position != (target if accepted else 0x4321) or
                    (clock.phase, clock.countdown) != (phase_out, countdown) or
                    bytes(cpu.mem_read(0x392ce, 4)) !=
                    (bytes(4) if accepted else bytes((0x55, 0x1b, 0x34, 0x12)))):
                raise AssertionError(("return selection", direction, cell, selected, target,
                                      accepted, dispatch_boundary, position, phase_out, countdown))
            selection_cases += 1
    # The original rejects a selected coordinate outside the 64 by 32 map.
    edge_cases = 0
    for x, y in ((0, 0), (63, 0), (0, 31), (63, 31), (0, 12), (63, 12),
                 (20, 0), (20, 31)):
        for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
            tx, ty = x + dx, y + dy
            in_bounds = 0 <= tx < 64 and 0 <= ty < 32
            native_target = c.c_uint16()
            if target_for(x, y, (-direction) & 3, c.byref(native_target)) != in_bounds:
                raise AssertionError(("native return target edge", x, y, direction))
            if in_bounds and native_target.value != ((ty << 8) | tx):
                raise AssertionError(("native return target position", x, y, direction))
            if in_bounds:
                cpu.mem_write(0x37cb3 + ty * 64 + tx, bytes([0x28]))
            cpu.mem_write(0x31321, bytes([0]))
            cpu.mem_write(0x35e80, struct.pack("<HHH", x, y, direction))
            cpu.mem_write(0x38cfd, struct.pack("<H", 3))
            cpu.mem_write(0x392cf, bytes([0x1b]))
            cpu.mem_write(0x392fa, struct.pack("<HH", 82, 93))
            cpu.mem_write(0x3931a, struct.pack("<HHH", 0x4321, 88, 7))
            cpu.reg_write(UC_X86_REG_SP, 0xfffe)
            dispatch_boundary.clear()
            cpu.emu_start(0x16f53, 0, count=150)
            if len(dispatch_boundary) != 1 or (dispatch_boundary == [0x17163]) != in_bounds:
                raise AssertionError(("return selection edge", x, y, direction, dispatch_boundary))
            edge_cases += 1
    print(f"CAPPO return clock cases={len(cases)}, entry maps=100, map steps={checked}, "
          f"view cells=256, dispatch cases={len(dispatch_cases)}, selection cases={selection_cases}, edge cases={edge_cases}, differences=0")


if __name__ == "__main__":
    main()

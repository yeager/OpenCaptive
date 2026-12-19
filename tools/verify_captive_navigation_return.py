#!/usr/bin/env python3
"""Compare the native return update with local CAPPO instructions using Unicorn."""
import argparse
import ctypes as c
from itertools import product
import random
import struct
import subprocess
import tempfile
from pathlib import Path

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_EFLAGS


class Point(c.Structure):
    _fields_ = [("x", c.c_int16), ("y", c.c_int16)]


class Metadata(c.Structure):
    _fields_ = [(name, c.c_uint8) for name in ("x", "y", "flags", "type")]


class Points(c.Structure):
    _fields_ = [("a", Point * 50), ("b", Point * 100),
                ("ma", Metadata * 50), ("mb", Metadata * 100),
                ("reserved", Point), ("valid", c.c_bool)]


class ReturnState(c.Structure):
    _fields_ = [("dirty", c.c_uint8)] + [
        (name, c.c_uint16) for name in
        ("phase", "context", "return_phase", "selector", "special_counter",
         "point_index", "marked_count", "seed", "result", "route_aux")]


OFFSETS = {"dirty": 0x9297, "phase": 0x8cfd, "context": 0x8d75,
           "return_phase": 0x931e, "selector": 0x9320, "special_counter": 0x92f4,
           "point_index": 0x92e4, "marked_count": 0x92f0, "seed": 0x92e0,
           "result": 0x92f6, "route_aux": 0x92e2}


def read_live_return_state(memory, segment):
    """Read one explicitly identified DS from a local DOSBox-X dump."""
    base = segment * 16
    if len(memory) != 0x100000 or segment < 0 or base + 0x10000 > len(memory):
        raise ValueError("Expected a 1 MiB dump and a bounded real-mode DS")
    state = ReturnState()
    for name, offset in OFFSETS.items():
        size = 1 if name == "dirty" else 2
        setattr(state, name, int.from_bytes(memory[base + offset:base + offset + size], "little"))
    if state.point_index > 150:
        raise ValueError("Live point index is outside the navigation tables")
    return state


def verify_live_dump(module, lib, path, segment):
    """Replay live words through the native and original return dispatchers."""
    memory = Path(path).read_bytes()
    state = read_live_return_state(memory, segment)
    base = segment * 16
    points = Points()
    index = state.point_index
    if index:
        at = base + 0x9652 + 4 * (index - 1)
        marker = points.ma[index - 1] if index <= 50 else points.mb[index - 51]
        marker.flags, marker.type = memory[at:at + 2]
    dispatch = lib.captive_navigation_return_dispatch
    dispatch.argtypes = [c.POINTER(Points), c.POINTER(ReturnState)]
    dispatch.restype = c.c_int
    expected = dispatch(c.byref(points), c.byref(state))

    cs, ds = 0x1000, 0x5000
    machine = Uc(UC_ARCH_X86, UC_MODE_16)
    machine.mem_map(0, 0x100000)
    machine.mem_write(cs * 16, module[:0x10000])
    machine.mem_write(ds * 16, memory[base:base + 0x10000])
    machine.reg_write(UC_X86_REG_CS, cs)
    machine.reg_write(UC_X86_REG_DS, ds)
    machine.reg_write(UC_X86_REG_EFLAGS, 2)
    boundaries = {0x6524, 0x6483, 0x6480, 0x64ee, 0x64ff, 0x6506}
    reached = []

    def stop(uc, address, size, user):
        offset = address - cs * 16
        if offset in boundaries:
            reached.append(0x64f9 if offset == 0x64ff else 0x6500 if offset == 0x6506 else offset)
            uc.emu_stop()

    machine.hook_add(UC_HOOK_CODE, stop)
    machine.emu_start(cs * 16 + 0x6440, 0, count=150)
    if reached != [expected]:
        raise AssertionError(f"Live dispatcher boundary mismatch: {reached} versus {expected:#x}")
    for name, offset in OFFSETS.items():
        size = 1 if name == "dirty" else 2
        actual = int.from_bytes(machine.mem_read(ds * 16 + offset, size), "little")
        if actual != getattr(state, name):
            raise AssertionError(f"Live dispatcher mismatch in {name}")
    if index:
        actual = machine.mem_read(ds * 16 + 0x9652 + 4 * (index - 1), 1)[0]
        if actual != marker.flags:
            raise AssertionError("Live dispatcher marker flags differ")
    print(f"Live DS:{segment:04X} dispatcher matched through boundary {expected:04X}")


def verify_dispatch(module, lib, rng):
    dispatch = lib.captive_navigation_return_dispatch
    dispatch.argtypes = [c.POINTER(Points), c.POINTER(ReturnState)]
    dispatch.restype = c.c_int
    cs, ds = 0x1000, 0x5000
    code_base, data_base = cs * 16, ds * 16
    boundaries = {0x6524: 0x6524, 0x6483: 0x6483, 0x6480: 0x6480,
                  0x64ee: 0x64ee, 0x64ff: 0x64f9, 0x6506: 0x6500}
    seen = set()
    edge_cases = list(product(range(6), (0, 1, 40, 65535), (0, 1), (0, 2)))
    for case in range(1000 + len(edge_cases)):
        state = ReturnState()
        state.dirty = rng.choice((0, 1, 255))
        state.phase = rng.randrange(5)
        state.context = rng.choice((0, 1, 65535))
        state.return_phase = rng.randrange(5)
        state.selector = rng.choice((0, 1, 2, 6, 14))
        state.special_counter = rng.choice((0, 1, 39, 40, 41, 65535))
        state.point_index = rng.randrange(151)
        state.marked_count, state.seed = rng.randrange(65536), rng.randrange(65536)
        state.result, state.route_aux = rng.randrange(65536), rng.randrange(65536)
        edge = case >= 1000
        if edge:
            state.return_phase, state.special_counter, state.context, state.selector = edge_cases[case - 1000]
            state.phase, state.dirty, state.point_index = 3, 0xFF, 1
        original = ReturnState.from_buffer_copy(state)
        points = Points()
        index = state.point_index
        marker_type, flags = rng.randrange(11), rng.randrange(256)
        if index:
            marker = points.ma[index - 1] if index <= 50 else points.mb[index - 51]
            marker.type, marker.flags = marker_type, flags
        result = dispatch(c.byref(points), c.byref(state))
        seen.add(result)
        machine = Uc(UC_ARCH_X86, UC_MODE_16)
        machine.mem_map(0, 0x100000)
        machine.mem_write(code_base, module[:0x10000])
        machine.reg_write(UC_X86_REG_CS, cs)
        machine.reg_write(UC_X86_REG_DS, ds)
        machine.reg_write(UC_X86_REG_EFLAGS, 2)
        for name, offset in OFFSETS.items():
            value = getattr(original, name)
            machine.mem_write(data_base + offset,
                              struct.pack("<B" if name == "dirty" else "<H", value))
        if edge:
            # Run the real north-edge check before the return dispatcher.
            # A matching edge sets dirty; the dispatcher still depends on
            # the independently supplied return phase and context.
            machine.mem_write(data_base + 0x9297, b"\x00")
            for offset, value in ((0x5E80, 12), (0x5E82, 0), (0x5E7E, 12)):
                machine.mem_write(data_base + offset, struct.pack("<H", value))
            machine.mem_write(data_base + 0x5E84, b"\x00")
            machine.emu_start(code_base + 0x700E, code_base + 0x7023, count=30)
            assert machine.mem_read(data_base + 0x9297, 1)[0] == 0xFF
        if index:
            machine.mem_write(data_base + 0x9652 + 4 * (index - 1),
                              bytes((flags, marker_type)))
        reached = []
        def stop(uc, address, size, user):
            offset = address - code_base
            if offset in boundaries:
                reached.append(boundaries[offset])
                uc.emu_stop()
        machine.hook_add(UC_HOOK_CODE, stop)
        machine.emu_start(code_base + 0x6440, code_base + 0x6600, count=150)
        assert reached == [result], (reached, result, [(n, getattr(original, n)) for n in OFFSETS])
        for name, offset in OFFSETS.items():
            size = 1 if name == "dirty" else 2
            actual = int.from_bytes(machine.mem_read(data_base + offset, size), "little")
            assert getattr(state, name) == actual, (name, getattr(state, name), actual, result, [(n, getattr(original, n)) for n in OFFSETS])
        if index:
            marker = points.ma[index - 1] if index <= 50 else points.mb[index - 51]
            actual = machine.mem_read(data_base + 0x9652 + 4 * (index - 1), 1)[0]
            assert marker.flags == actual
    assert seen == set(boundaries.values()), seen
    print(f"CAPPO return dispatcher matched 1000 states and {len(edge_cases)} edge continuations")


def verify_special_counter_sequence(module, lib, reserved=False):
    """Compare successive dirty dispatches through the counter boundary.

    External refresh routines are intercepted at the existing dispatcher
    boundaries. This checks dispatcher words, not the live frame cadence.
    """
    dispatch = lib.captive_navigation_return_dispatch
    dispatch.argtypes = [c.POINTER(Points), c.POINTER(ReturnState)]
    dispatch.restype = c.c_int
    state = ReturnState(dirty=0xFF, phase=3 if reserved else 1,
                        selector=1 if reserved else 2, special_counter=1,
                        point_index=0 if reserved else 1, marked_count=9,
                        seed=65535, route_aux=77)
    points = Points()
    points.ma[0].type = 1
    cs, ds = 0x1000, 0x5000
    machine = Uc(UC_ARCH_X86, UC_MODE_16)
    machine.mem_map(0, 0x100000)
    machine.mem_write(cs * 16, module[:0x10000])
    machine.reg_write(UC_X86_REG_CS, cs)
    machine.reg_write(UC_X86_REG_DS, ds)
    machine.reg_write(UC_X86_REG_EFLAGS, 2)
    base = ds * 16
    for name, offset in OFFSETS.items():
        machine.mem_write(base + offset, struct.pack("<B" if name == "dirty" else "<H",
                                                    getattr(state, name)))
    machine.mem_write(base + 0x9652, b"\x00\x01")
    boundaries = {0x6524, 0x6483, 0x6480, 0x64ee, 0x64ff, 0x6506}
    reached = []

    def stop(uc, address, size, user):
        offset = address - cs * 16
        if offset in boundaries:
            reached.append(offset)
            uc.emu_stop()

    machine.hook_add(UC_HOOK_CODE, stop)
    for tick in range(40):
        reached.clear()
        result = dispatch(c.byref(points), c.byref(state))
        machine.emu_start(cs * 16 + 0x6440, 0, count=150)
        assert reached == [result], (tick, reached, result)
        for name, offset in OFFSETS.items():
            size = 1 if name == "dirty" else 2
            actual = int.from_bytes(machine.mem_read(base + offset, size), "little")
            assert getattr(state, name) == actual, (tick, name, getattr(state, name), actual)
        if result == 0x64ee:
            assert tick == 39 and state.seed == 0 and state.marked_count == 0
            if not reserved:
                assert points.ma[0].flags & 2
                assert machine.mem_read(base + 0x9652, 1)[0] == points.ma[0].flags
            break
    else:
        raise AssertionError("Special counter did not reach the reset boundary")
    print(f"CAPPO special counter matched 40 successive calls (reserved={reserved})")


def verify_route_counter_sequences(module, lib):
    """Compare repeated dispatches at route-table boundaries and counter wrap."""
    dispatch = lib.captive_navigation_return_dispatch
    dispatch.argtypes = [c.POINTER(Points), c.POINTER(ReturnState)]
    dispatch.restype = c.c_int
    cases = [(index, 2, 1, 1) for index in range(1, 151)]
    cases += list(product((0, 1, 49, 50, 51, 100, 150), (0, 1, 2, 6, 14),
                          (0, 1, 10), (1, 39, 40, 65535)))
    cs, ds = 0x1000, 0x5000
    base = ds * 16
    boundaries = {0x6524: 0x6524, 0x6483: 0x6483, 0x6480: 0x6480,
                  0x64ee: 0x64ee, 0x64ff: 0x64f9, 0x6506: 0x6500}
    calls = 0
    for index, selector, marker_type, counter in cases:
        state = ReturnState(dirty=0xFF, phase=1, selector=selector,
                            special_counter=counter, point_index=index,
                            marked_count=65535, seed=65535, route_aux=77)
        points = Points()
        marker = None
        if index:
            marker = points.ma[index - 1] if index <= 50 else points.mb[index - 51]
            marker.type, marker.flags = marker_type, 0x81
        machine = Uc(UC_ARCH_X86, UC_MODE_16)
        machine.mem_map(0, 0x100000)
        machine.mem_write(cs * 16, module[:0x10000])
        machine.reg_write(UC_X86_REG_CS, cs)
        machine.reg_write(UC_X86_REG_DS, ds)
        machine.reg_write(UC_X86_REG_EFLAGS, 2)
        for name, offset in OFFSETS.items():
            machine.mem_write(base + offset, struct.pack(
                "<B" if name == "dirty" else "<H", getattr(state, name)))
        if marker is not None:
            machine.mem_write(base + 0x9652 + 4 * (index - 1),
                              bytes((marker.flags, marker.type)))
        reached = []
        def stop(uc, address, size, user):
            offset = address - cs * 16
            if offset in boundaries:
                reached.append(boundaries[offset])
                uc.emu_stop()
        machine.hook_add(UC_HOOK_CODE, stop)
        for tick in range(42):
            reached.clear()
            result = dispatch(c.byref(points), c.byref(state))
            machine.emu_start(cs * 16 + 0x6440, 0, count=150)
            calls += 1
            assert reached == [result], (index, selector, counter, tick, reached, result)
            for name, offset in OFFSETS.items():
                size = 1 if name == "dirty" else 2
                actual = int.from_bytes(machine.mem_read(base + offset, size), "little")
                assert getattr(state, name) == actual, (index, tick, name)
            if marker is not None:
                actual = machine.mem_read(base + 0x9652 + 4 * (index - 1), 1)[0]
                assert marker.flags == actual, (index, tick, "marker flags")
            # A wrapped counter can clear dirty before a terminal boundary.
            # The live loop will not dispatch again until a new event sets it.
            if not state.dirty or result in (0x64ee, 0x64f9, 0x6500):
                break
        else:
            raise AssertionError(("counter did not finish", index, selector, counter))
    print(f"CAPPO route counter sequences matched {len(cases)} cases, {calls} dispatches")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", help="local authenticated CAPPO.EXE")
    parser.add_argument("unpacker", help="built captive_cappo_unpack executable")
    parser.add_argument("library", help="shared library built from captive_navigation.c")
    parser.add_argument("--live-dump", type=Path, help="local 1 MiB DOSBox-X dump to replay")
    parser.add_argument("--live-ds", type=lambda value: int(value, 16),
                        help="observed navigation data segment in hexadecimal")
    args = parser.parse_args()
    if (args.live_dump is None) != (args.live_ds is None):
        parser.error("--live-dump and --live-ds must be supplied together")
    with tempfile.TemporaryDirectory() as directory:
        module_path = Path(directory) / "module.bin"
        subprocess.run([args.unpacker, args.exe, str(module_path)], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        module = module_path.read_bytes()
    lib = c.CDLL(args.library)
    if args.live_dump is not None:
        verify_live_dump(module, lib, args.live_dump, args.live_ds)
        return
    update = lib.captive_navigation_apply_return
    update.argtypes = [c.POINTER(Points), c.c_uint16, c.c_uint16, c.c_uint16,
                       c.POINTER(c.c_uint16), c.POINTER(c.c_uint16)]
    update.restype = c.c_bool
    rng = random.Random(6400)
    cs, ds = 0x1000, 0x5000
    code_base, data_base = cs * 16, ds * 16
    for _ in range(500):
        index = rng.randrange(151)
        selector, special = rng.choice((0, 1, 2, 6, 14)), rng.choice((0, 1, 65535))
        seed_value, count_value = rng.randrange(65536), rng.randrange(65536)
        marker_type, flags = rng.randrange(11), rng.randrange(256)
        points = Points()
        if index:
            marker = points.ma[index - 1] if index <= 50 else points.mb[index - 51]
            marker.type, marker.flags = marker_type, flags
        seed, count = c.c_uint16(seed_value), c.c_uint16(count_value)
        advanced = update(c.byref(points), index, selector, special,
                          c.byref(count), c.byref(seed))

        machine = Uc(UC_ARCH_X86, UC_MODE_16)
        machine.mem_map(0, 0x100000)
        machine.mem_write(code_base, module[:0x10000])
        machine.reg_write(UC_X86_REG_CS, cs)
        machine.reg_write(UC_X86_REG_DS, ds)
        machine.reg_write(UC_X86_REG_EFLAGS, 2)

        def put_word(offset, value):
            machine.mem_write(data_base + offset, struct.pack("<H", value))

        for offset, value in ((0x92e4, index), (0x9320, selector),
                              (0x92f4, special), (0x92e0, seed_value),
                              (0x92f0, count_value)):
            put_word(offset, value)
        if index:
            machine.mem_write(data_base + 0x9652 + 4 * (index - 1),
                              bytes((flags, marker_type)))
        stops = {code_base + x for x in (0x64d6, 0x64f9, 0x6500)}

        def stop_at_boundary(uc, address, size, user):
            if address in stops:
                uc.emu_stop()

        machine.hook_add(UC_HOOK_CODE, stop_at_boundary)
        machine.emu_start(code_base + 0x64a2, code_base + 0x6500, count=100)
        def word(offset):
            return struct.unpack("<H", machine.mem_read(data_base + offset, 2))[0]

        assert seed.value == word(0x92e0) and count.value == word(0x92f0)
        assert advanced == (selector != 0 and special != 0)
        if index:
            marker = points.ma[index - 1] if index <= 50 else points.mb[index - 51]
            actual = machine.mem_read(data_base + 0x9652 + 4 * (index - 1), 1)[0]
            assert marker.flags == actual
    print("CAPPO return update matched 500 local instruction comparisons")
    verify_dispatch(module, lib, rng)
    verify_special_counter_sequence(module, lib)
    verify_special_counter_sequence(module, lib, reserved=True)
    verify_route_counter_sequences(module, lib)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Compare the native proximity gate with local CAPPO instructions."""
import argparse
import ctypes as c
from pathlib import Path
import random
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SI,
                              UC_X86_REG_DX, UC_X86_REG_IP, UC_X86_REG_BP,
                              UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_AX)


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
        compare_selectors(module, native)
        compare_random_steps(module, native)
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

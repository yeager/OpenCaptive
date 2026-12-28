#!/usr/bin/env python3
"""Compare native placement writes with local CAPPO execution in Unicorn.

Requires a C compiler, Python unicorn and the project's captive_cappo_unpack
tool. All unpacked media and the temporary shared library stay outside git.
Object-event calls and the placement writer are intercepted. The comparison
covers the writer arguments, RNG state and special-path branch.
"""
import argparse
import ctypes as c
import os
from pathlib import Path
import random
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
    UC_X86_REG_SI, UC_X86_REG_BP, UC_X86_REG_DX, UC_X86_REG_CX,
    UC_X86_REG_BX, UC_X86_REG_IP, UC_X86_REG_FLAGS,
)


class Placement(c.Structure):
    _fields_ = [("source", c.c_uint8), ("ordinal", c.c_uint8),
                ("packed", c.c_uint8), ("value", c.c_uint16)]


class InstanceResult(c.Structure):
    _fields_ = [("placements", Placement * 9), ("count", c.c_size_t),
                ("flags", c.c_uint8), ("special", c.c_bool)]


class PlacementSlots(c.Structure):
    _fields_ = [("slots", c.c_uint8 * 256), ("cursor", c.c_uint16)]


class PlacementWrites(c.Structure):
    _fields_ = [("written", c.c_size_t), ("rejected", c.c_size_t)]


def compare_writes(module, library):
    fn = library.captive_cappo_placement_write
    fn.argtypes = [c.POINTER(PlacementSlots), c.c_uint16, c.c_uint8, c.POINTER(Placement)]
    fn.restype = c.c_bool
    rng = random.Random(427)
    cs, ds = 0x1000, 0x1E3F
    base = ds * 16
    for case in range(1000):
        slots = PlacementSlots()
        initial = bytearray(rng.randbytes(256))
        for i in range(32):
            initial[i * 8 + 1] = (initial[i * 8 + 1] & 127) | (128 if rng.randrange(8) == 0 else 0)
        if case % 10 == 0:
            for i in range(32):
                initial[i * 8 + 1] &= 127
        slots.slots[:] = initial
        slots.cursor = rng.randrange(32) * 8
        cursor = slots.cursor
        position, high = rng.randrange(65536), rng.randrange(256)
        item = Placement(rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.randrange(65536))
        success = fn(c.byref(slots), position, high, c.byref(item))
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        cpu.mem_write(base + 0x5EF5, bytes(initial))
        cpu.mem_write(base + 0x5FF5, cursor.to_bytes(2, "little"))
        cpu.mem_write(base + 0xB001, bytes([item.source, high, item.ordinal]))
        cpu.mem_write(0x80000 + 0xFF00, b"\x00\x01")
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                           (UC_X86_REG_SS, 0x8000), (UC_X86_REG_SP, 0xFF00),
                           (UC_X86_REG_SI, 0xB000), (UC_X86_REG_BP, item.value),
                           (UC_X86_REG_CX, position), (UC_X86_REG_DX, item.packed >> 6),
                           (UC_X86_REG_BX, item.packed & 63)):
            cpu.reg_write(reg, value)

        def hook(machine, address, _size, _user):
            if address == cs * 16 + 0x100:
                machine.emu_stop()

        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x4FD1, 0, count=1000)
        actual = bytes(cpu.mem_read(base + 0x5EF5, 256))
        actual_cursor = int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little")
        actual_success = bool(cpu.reg_read(UC_X86_REG_FLAGS) & 0x40)
        if (actual, actual_cursor, actual_success) != (bytes(slots.slots), slots.cursor, success):
            raise AssertionError(f"Placement slot mismatch in case {case}: "
                                 f"cursor {actual_cursor}/{slots.cursor}, success {actual_success}/{success}, "
                                 f"first difference {next((i for i in range(256) if actual[i] != slots.slots[i]), None)}")
    return 1000


def compare_groups(module, library):
    fn = library.captive_cappo_spawn_resolve_group
    fn.argtypes = [c.c_void_p, c.c_size_t, c.c_uint8, c.c_void_p, c.c_size_t,
                   c.c_uint8, c.POINTER(c.c_uint16), c.POINTER(InstanceResult), c.c_size_t]
    fn.restype = c.c_bool
    write_group = library.captive_cappo_placement_write_group
    write_group.argtypes = [c.POINTER(PlacementSlots), c.c_uint16, c.c_uint8,
                            c.POINTER(InstanceResult), c.c_size_t, c.POINTER(PlacementWrites)]
    write_group.restype = c.c_bool
    buffer = c.create_string_buffer(module)
    rng = random.Random(919)
    cs, ds = 0x1000, 0x1E3F
    base = ds * 16
    for case in range(500):
        direction = rng.randrange(4)
        flags = rng.choice((0, 0x10, 0x14))
        n = rng.randrange(1, 8)
        instances = bytearray()
        for _ in range(n):
            selector = rng.choice(module[0x0E3F * 16 + 0xA30F + direction * 8:
                                         0x0E3F * 16 + 0xA30F + direction * 8 + 6])
            instances.extend((rng.randrange(64), selector & 31, 0, 0, 0, rng.randrange(256), 0, 0))
        seed = rng.randrange(65536)
        word = c.c_uint16(seed)
        out = (InstanceResult * n)()
        raw = c.create_string_buffer(bytes(instances))
        if not fn(buffer, len(module), flags, raw, n, direction, c.byref(word), out, n):
            raise AssertionError(f"Native group rejected case {case}")
        expected = [(p.source, p.ordinal, p.packed, p.value)
                    for result in out for p in result.placements[:result.count]]
        slot_rng = random.Random(case)
        initial = bytearray(slot_rng.randbytes(256))
        for i in range(32):
            initial[i * 8 + 1] = (initial[i * 8 + 1] & 127) | (
                128 if case % 5 and slot_rng.randrange(3) == 0 else 0)
        slots = PlacementSlots()
        slots.slots[:] = initial
        slots.cursor = slot_rng.randrange(32) * 8
        cursor = slots.cursor
        source_high = slot_rng.randrange(256)
        writes = PlacementWrites()
        if not write_group(c.byref(slots), 0x1234, source_high, out, n, c.byref(writes)):
            raise AssertionError(f"Native group writer rejected case {case}")
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(cs * 16, module)
        cpu.mem_write(base + 0xB005, bytes([flags]))
        cpu.mem_write(base + 0xB008, bytes(instances))
        cpu.mem_write(base + 0x8D8B, seed.to_bytes(2, "little"))
        cpu.mem_write(base + 0x5EF5, bytes(initial))
        cpu.mem_write(base + 0x5FF5, cursor.to_bytes(2, "little"))
        cpu.mem_write(base + 0xA16C, bytes([source_high]))
        cpu.mem_write(0x80000 + 0xFF00, b"\x00\x01")
        for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                           (UC_X86_REG_SS, 0x8000), (UC_X86_REG_SP, 0xFF00),
                           (UC_X86_REG_SI, 0xB000), (UC_X86_REG_BP, 8 + n * 8),
                           (UC_X86_REG_DX, direction), (UC_X86_REG_CX, 0x1234)):
            cpu.reg_write(reg, value)
        actual = []

        def hook(machine, address, _size, _user):
            ip = address - cs * 16
            if ip == 0x100:
                machine.emu_stop()
            elif ip in (0x4FD1, 0xA029):
                if ip == 0x4FD1:
                    si = machine.reg_read(UC_X86_REG_SI)
                    dx = machine.reg_read(UC_X86_REG_DX)
                    bx = machine.reg_read(UC_X86_REG_BX)
                    actual.append((machine.mem_read(base + si + 1, 1)[0],
                                   machine.mem_read(base + si + 3, 1)[0],
                                   ((dx & 3) << 6) | (bx & 255),
                                   machine.reg_read(UC_X86_REG_BP)))
                    return  # execute the original slot writer
                sp = machine.reg_read(UC_X86_REG_SP)
                ss = machine.reg_read(UC_X86_REG_SS)
                ret = int.from_bytes(machine.mem_read(ss * 16 + sp, 2), "little")
                machine.reg_write(UC_X86_REG_SP, (sp + 2) & 65535)
                machine.reg_write(UC_X86_REG_IP, ret)

        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(cs * 16 + 0x99C5, 0, count=100000)
        actual_rng = int.from_bytes(cpu.mem_read(base + 0x8D8B, 2), "little")
        special = int.from_bytes(cpu.mem_read(base + 0x92F4, 2), "little") == 1
        if special and cpu.mem_read(base + 0x9297, 1)[0] != 0xFF:
            raise AssertionError(f"Special continuation did not mark navigation dirty in case {case}")
        selectors = [cpu.mem_read(base + 0xB009 + i * 8, 1)[0] for i in range(n)]
        expected_selectors = [instances[i * 8 + 1] | out[i].flags for i in range(n)]
        if (actual, actual_rng, special, selectors) != (
                expected, word.value, any(r.special for r in out), expected_selectors):
            raise AssertionError(f"Group mismatch in case {case}: "
                                 f"writes {len(actual)}/{len(expected)}, rng {actual_rng}/{word.value}, "
                                 f"special {special}/{any(r.special for r in out)}, "
                                 f"selectors {selectors}/{expected_selectors}, "
                                 f"first difference {next(((a, b) for a, b in zip(actual, expected) if a != b), None)}")
        actual_slots = bytes(cpu.mem_read(base + 0x5EF5, 256))
        actual_cursor = int.from_bytes(cpu.mem_read(base + 0x5FF5, 2), "little")
        expected_written = min(sum(bool(initial[i * 8 + 1] & 128) for i in range(32)), len(actual))
        if (writes.written, writes.rejected) != (expected_written, len(actual) - expected_written):
            raise AssertionError(f"Group write count mismatch in case {case}")
        if (actual_slots, actual_cursor, writes.written + writes.rejected) != (
                bytes(slots.slots), slots.cursor, len(actual)):
            raise AssertionError(f"Group slot ring mismatch in case {case}")
    return 500


def compare(module, library):
    fn = library.captive_cappo_spawn_resolve
    fn.argtypes = [c.c_void_p, c.c_size_t, c.c_uint8, c.c_uint8, c.c_uint8,
                   c.c_uint8, c.POINTER(c.c_uint16), c.POINTER(Placement),
                   c.POINTER(c.c_size_t), c.POINTER(c.c_bool)]
    fn.restype = c.c_bool
    buffer = c.create_string_buffer(module)
    cs, ds = 0x1000, 0x1E3F
    base = ds * 16
    random_source = random.Random(72)
    cases = 0
    for candidate in range(64):
        for direction in range(4):
            for selector in range(32):
                for chance in (0, 255):
                    seed = random_source.randrange(65536)
                    out = (Placement * 9)()
                    count, special, rng = c.c_size_t(), c.c_bool(), c.c_uint16(seed)
                    if not fn(buffer, len(module), candidate, selector, chance,
                              direction, c.byref(rng), out, c.byref(count),
                              c.byref(special)):
                        raise ValueError(f"Native decoder rejected candidate {candidate}")
                    expected = [(p.source, p.ordinal, p.packed, p.value)
                                for p in out[:count.value]]
                    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                    cpu.mem_map(0, 0x100000)
                    cpu.mem_write(cs * 16, module)
                    cpu.mem_write(base + 0xB000, bytes([
                        0, 0, 0, 0, 0, 0x10, 0, 0, candidate, selector,
                        0, 0, 0, chance, 0, 0]))
                    cpu.mem_write(base + 0x8D8B, seed.to_bytes(2, "little"))
                    cpu.mem_write(0x80000 + 0xFF00, b"\x00\x01")
                    for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                                       (UC_X86_REG_SS, 0x8000), (UC_X86_REG_SP, 0xFF00),
                                       (UC_X86_REG_SI, 0xB000), (UC_X86_REG_BP, 16),
                                       (UC_X86_REG_DX, direction), (UC_X86_REG_CX, 0x1234)):
                        cpu.reg_write(reg, value)
                    actual = []

                    def hook(machine, address, _size, _user):
                        ip = address - cs * 16
                        if ip == 0x100:
                            machine.emu_stop()
                            return
                        if ip not in (0x4FD1, 0xA029):
                            return
                        if ip == 0x4FD1:
                            si = machine.reg_read(UC_X86_REG_SI)
                            bp = machine.reg_read(UC_X86_REG_BP)
                            dx = machine.reg_read(UC_X86_REG_DX)
                            bx = machine.reg_read(UC_X86_REG_BX)
                            source = machine.mem_read(base + si + 1, 1)[0]
                            ordinal = machine.mem_read(base + si + 3, 1)[0]
                            actual.append((source, ordinal, ((dx & 3) << 6) | (bx & 255), bp))
                        sp = machine.reg_read(UC_X86_REG_SP)
                        ss = machine.reg_read(UC_X86_REG_SS)
                        ret = int.from_bytes(machine.mem_read(ss * 16 + sp, 2), "little")
                        machine.reg_write(UC_X86_REG_SP, (sp + 2) & 65535)
                        machine.reg_write(UC_X86_REG_IP, ret)

                    cpu.hook_add(UC_HOOK_CODE, hook)
                    cpu.emu_start(cs * 16 + 0x99C5, 0, count=10000)
                    actual_rng = int.from_bytes(cpu.mem_read(base + 0x8D8B, 2), "little")
                    actual_special = int.from_bytes(cpu.mem_read(base + 0x92F4, 2), "little") == 1
                    if actual_special and cpu.mem_read(base + 0x9297, 1)[0] != 0xFF:
                        raise AssertionError("Special continuation did not mark navigation dirty")
                    if (actual, actual_rng, actual_special) != (expected, rng.value, special.value):
                        raise AssertionError(f"Mismatch at candidate={candidate} direction={direction} "
                                             f"selector={selector} chance={chance} seed={seed}")
                    cases += 1
    return cases


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("unpacker", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(prefix="opencaptive-spawn-") as directory:
        temp = Path(directory)
        module_path = temp / "module.bin"
        subprocess.run([str(args.unpacker.resolve()), str(args.cappo.resolve()), str(module_path)],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        library_path = temp / "spawn.so"
        subprocess.run([os.environ.get("CC", "cc"), "-shared", "-fPIC",
                        "-I", str(root / "include"),
                        str(root / "src/data/captive_cappo_spawn_data.c"),
                        str(root / "src/data/captive_spawn_dispatch.c"),
                        "-o", str(library_path)], check=True)
        module = module_path.read_bytes()
        library = c.CDLL(str(library_path))
        cases = compare(module, library)
        groups = compare_groups(module, library)
        writes = compare_writes(module, library)
    print(f"CAPPO placement writer arguments matched in {cases} cases")
    print(f"CAPPO ordered instance groups matched in {groups} cases")
    print(f"CAPPO placement slot writes matched in {writes} cases")


if __name__ == "__main__":
    main()

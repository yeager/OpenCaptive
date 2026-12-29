#!/usr/bin/env python3
"""Compare represented disable/drop ordering and mutations with local CAPPO.

The map-placement call is replaced by a deterministic success/failure gate.
The original transfer preparation and record clearing still execute in Unicorn.
"""
import argparse
import ctypes
from pathlib import Path
import random
import subprocess
import sys
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_DS,
    UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_DI,
    UC_X86_REG_IP, UC_X86_REG_EFLAGS)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        source, library = Path(directory) / "drop.c", Path(directory) / "drop.so"
        source.write_text(r'''
#include "captive_components.h"
#include <stdlib.h>
#include <string.h>
int run(const uint8_t *module, size_t size, uint8_t *items, uint8_t *raw,
        uint32_t energy, unsigned limit, uint8_t *drops) {
    if (limit > 20 || !combat_captive_configure_components(module, size)) return -1;
    GameState *gs = calloc(1, sizeof(*gs));
    if (!gs) return -1;
    gs->game_type = GAME_CAPTIVE;
    gs->captive_runtime_active = true;
    gs->num_levels = 1;
    gs->party_x = gs->party_y = 10;
    gs->levels[0].cells[10][10].captive_code = 0x20;
    gs->captive_floor_component_count = CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY - limit;
    Droid *d = &gs->droids[0];
    d->captive_components_valid = d->captive_disabled = true;
    d->captive_disable_energy = energy;
    memcpy(d->items, items, 10);
    memcpy(d->captive_components, raw, 40);
    combat_captive_resolve_disabled(gs);
    unsigned count = gs->captive_floor_component_count - (CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY - limit);
    memcpy(items, d->items, 10);
    memcpy(raw, d->captive_components, 40);
    for (unsigned i = 0; i < count; ++i)
        memcpy(drops + 4*i, gs->captive_floor_components[CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY - limit + i].raw, 4);
    free(gs);
    return (int)count;
}
int run_full(const uint8_t *module, size_t size, uint8_t *carried, uint8_t *raw,
             uint32_t energy, unsigned limit, uint8_t *drops) {
    if (limit > 33 || !combat_captive_configure_components(module, size)) return -1;
    GameState *gs = calloc(1, sizeof(*gs));
    if (!gs) return -1;
    gs->game_type = GAME_CAPTIVE;
    gs->captive_runtime_active = true;
    gs->num_levels = 1;
    gs->party_x = gs->party_y = 10;
    gs->levels[0].cells[10][10].captive_code = 0x20;
    gs->captive_floor_component_count = CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY - limit;
    Droid *d = &gs->droids[0];
    d->captive_components_valid = d->captive_disabled = true;
    d->captive_disable_energy = energy;
    memcpy(d->captive_carried_extra, carried, 23 * 4);
    memcpy(d->captive_components, raw, 10 * 4);
    combat_captive_resolve_disabled(gs);
    unsigned count = gs->captive_floor_component_count - (CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY - limit);
    memcpy(carried, d->captive_carried_extra, 23 * 4);
    memcpy(raw, d->captive_components, 10 * 4);
    for (unsigned i = 0; i < count; ++i)
        memcpy(drops + 4*i, gs->captive_floor_components[CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY - limit + i].raw, 4);
    free(gs);
    return (int)count;
}
''')
        flags = ["-dynamiclib", "-undefined", "dynamic_lookup"] if sys.platform == "darwin" else ["-shared", "-fPIC"]
        subprocess.run(["cc", *flags, "-I", str(root / "include"), str(source),
                        str(root / "src/engine/captive_components.c"), "-o", str(library)], check=True)
        run = ctypes.CDLL(str(library)).run
        ptr = ctypes.POINTER(ctypes.c_uint8)
        run.argtypes = [ptr, ctypes.c_size_t, ptr, ptr, ctypes.c_uint32, ctypes.c_uint, ptr]
        run.restype = ctypes.c_int
        run_full = ctypes.CDLL(str(library)).run_full
        run_full.argtypes = run.argtypes
        run_full.restype = ctypes.c_int
        module = (ctypes.c_uint8 * len(image)).from_buffer_copy(image)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        cpu.mem_write(0x30000, image[0xe3f0:0xe3f0 + 0xa200])
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_SS, 0x8000)):
            cpu.reg_write(reg, value)
        attempts = []
        limit = [0]
        record = 0x8dc7

        def hook(uc, address, _size, _context):
            if address == 0x183c1:
                uc.emu_stop()
            elif address == 0x18419:
                si = uc.reg_read(UC_X86_REG_SI)
                attempts.append(bytes(uc.mem_read(0x30000 + si, 4)))
                success = len(attempts) <= limit[0]
                sp = uc.reg_read(UC_X86_REG_SP)
                ret = int.from_bytes(uc.mem_read(0x80000 + sp, 2), "little")
                uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
                flags = uc.reg_read(UC_X86_REG_EFLAGS)
                uc.reg_write(UC_X86_REG_EFLAGS, (flags | 0x40) if success else (flags & ~0x40))
                uc.reg_write(UC_X86_REG_IP, ret)

        cpu.hook_add(UC_HOOK_CODE, hook)

        def call(address, si, di):
            cpu.mem_write(0x8ff00, b"\x00\x01")
            for reg, value in ((UC_X86_REG_SP, 0xff00), (UC_X86_REG_SI, si),
                               (UC_X86_REG_DI, di), (UC_X86_REG_AX, 0)):
                cpu.reg_write(reg, value)
            cpu.emu_start(0x10000 + address, 0x10100, count=10000)

        rng = random.Random(0x835a)
        ids_to_kind = {48: 91, 55: 99, 128: 92, 129: 93}
        for case in range(500):
            ids = bytes(rng.choice((0, 0, *ids_to_kind)) for _ in range(10))
            raw = b"".join(bytes((0, rng.randrange(25), rng.randrange(256), rng.randrange(256)))
                           if rng.randrange(4) else bytes(4) for _ in range(10))
            energy = rng.randrange(0x1000000)
            limit[0] = rng.randrange(21)
            address = 0x30000 + record
            cpu.mem_write(address, bytes(0x10e))
            for slot, item in enumerate(ids):
                if item:
                    cpu.mem_write(address + 0x36 + 4*slot, bytes((0, ids_to_kind[item], 0, 0)))
            cpu.mem_write(address + 0x96, raw)
            for slot in range(10):
                if raw[4*slot + 1]:
                    call(0x5d46, record + 0x96 + 4*slot, record)
            cpu.mem_write(address + 0x2a, energy.to_bytes(4, "little"))
            cpu.mem_write(0x30000 + 0x92ae, b"\0")
            attempts.clear()
            call(0x835a, 0, record)
            expected_count = min(len(attempts), limit[0])
            expected_drops = b"".join(attempts[:expected_count])
            expected_raw = bytes(cpu.mem_read(address + 0x96, 40))
            expected_ids = bytearray(ids)
            for slot in range(10):
                if expected_ids[slot]:
                    # Carried records are scanned forward before installed records.
                    ordinal = sum(bool(v) for v in ids[:slot + 1])
                    if ordinal <= expected_count:
                        expected_ids[slot] = 0
            actual_ids = (ctypes.c_uint8 * 10).from_buffer_copy(ids)
            actual_raw = (ctypes.c_uint8 * 40).from_buffer_copy(raw)
            drops = (ctypes.c_uint8 * 80)()
            count = run(module, len(image), actual_ids, actual_raw, energy, limit[0], drops)
            if (count != expected_count or bytes(drops[:4*count]) != expected_drops or
                bytes(actual_raw) != expected_raw or bytes(actual_ids) != bytes(expected_ids)):
                raise AssertionError(f"disable/drop mismatch in case {case}, limit={limit[0]}")
        print("500 CAPPO disable/drop sequences matched, including rejected placements")
        for case in range(500):
            records = [bytes((rng.randrange(256), rng.randrange(25, 114),
                              rng.randrange(256), rng.randrange(256))) if rng.randrange(2)
                       else bytes((0, rng.randrange(1, 25), rng.randrange(256), rng.randrange(256)))
                       for _ in range(10)]
            carried = [r if r[1] > 24 else bytes(4) for r in records]
            installed = [r if r[1] <= 24 else bytes(4) for r in records]
            address = 0x30000 + record
            cpu.mem_write(address, bytes(0x10e))
            cpu.mem_write(address + 0x36, b"".join(carried))
            cpu.mem_write(address + 0x96, b"".join(installed))
            for slot, raw_record in enumerate(installed):
                if raw_record[1]:
                    call(0x5d46, record + 0x96 + 4*slot, record)
            energy = rng.randrange(0x1000000)
            limit[0] = rng.randrange(21)
            cpu.mem_write(address + 0x2a, energy.to_bytes(4, "little"))
            attempts.clear()
            call(0x835a, 0, record)
            count = min(len(attempts), limit[0])
            expected = []
            for slot in range(10):
                a = bytes(cpu.mem_read(address + 0x36 + 4*slot, 4))
                b = bytes(cpu.mem_read(address + 0x96 + 4*slot, 4))
                expected.append(a if a[1] else b)
            actual = (ctypes.c_uint8 * 40).from_buffer_copy(b"".join(records))
            items = (ctypes.c_uint8 * 10)()
            drops = (ctypes.c_uint8 * 80)()
            result = run(module, len(image), items, actual, energy, limit[0], drops)
            if (result != count or bytes(drops[:4*count]) != b"".join(attempts[:count]) or
                bytes(actual) != b"".join(expected)):
                raise AssertionError(f"packed carried mismatch in case {case}")
        print("500 packed catalogue and installed record sequences matched")
        for case in range(500):
            carried = [bytes((0, rng.randrange(25, 114), rng.randrange(256), rng.randrange(256)))
                       if rng.randrange(4) else bytes(4) for _ in range(23)]
            installed = [bytes((0, rng.randrange(1, 25), rng.randrange(256), rng.randrange(256)))
                         if rng.randrange(4) else bytes(4) for _ in range(10)]
            address = 0x30000 + record
            cpu.mem_write(address, bytes(0x10e))
            cpu.mem_write(address + 0x36, b"".join(carried))
            cpu.mem_write(address + 0x96, b"".join(installed))
            for slot, raw_record in enumerate(installed):
                if raw_record[1]:
                    call(0x5d46, record + 0x96 + 4*slot, record)
            energy = rng.randrange(0x1000000)
            limit[0] = rng.randrange(34)
            cpu.mem_write(address + 0x2a, energy.to_bytes(4, "little"))
            attempts.clear()
            call(0x835a, 0, record)
            count = min(len(attempts), limit[0])
            actual_carried = (ctypes.c_uint8 * 92).from_buffer_copy(b"".join(carried))
            actual_raw = (ctypes.c_uint8 * 40).from_buffer_copy(b"".join(installed))
            drops = (ctypes.c_uint8 * 132)()
            result = run_full(module, len(image), actual_carried, actual_raw, energy, limit[0], drops)
            if (result != count or bytes(drops[:4*count]) != b"".join(attempts[:count]) or
                bytes(actual_carried) != bytes(cpu.mem_read(address + 0x36, 92)) or
                bytes(actual_raw) != bytes(cpu.mem_read(address + 0x96, 40))):
                raise AssertionError(f"full carried bank mismatch in case {case}")
        print("500 full 23-slot carried and 10-slot installed sequences matched")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Compare movement profile and 7F95 energy subtraction against local CAPPO.

The 8B79 condition/display continuation is stubbed for the subtraction
comparison. All executable bytes and synthetic records remain in memory.
"""
import argparse
import ctypes
from pathlib import Path
import random
import subprocess
import sys
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
    UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_IP, UC_X86_REG_AX, UC_X86_REG_BX,
    UC_X86_REG_DX)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    base = 0xe3f0
    scales = image[base + 0x9ba8:base + 0x9be8]
    classes = image[base + 0x9b22:base + 0x9b28]
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        source, library = Path(tmp) / "move.c", Path(tmp) / "move.so"
        source.write_text('#include "captive_combat_math.h"\n'
            'unsigned profile(uint8_t*r,uint8_t*s,uint8_t*c){'
            'return captive_combat_movement_profile(r,s,c);}\n'
            'uint32_t cost(uint8_t r[10][4],uint8_t*s,uint8_t*c){'
            'return captive_combat_movement_cost(r,s,c);}\n'
            'uint32_t xp(uint32_t x,uint8_t w){return captive_combat_movement_xp(x,w);}\n'
            'unsigned weight(uint8_t*r,uint16_t*w){return captive_combat_component_weight(r,w);}\n'
            'int catalogue(uint8_t*r,uint16_t*w){uint16_t out;'
            'return captive_combat_catalogue_weight(r,w,95,&out)?out:-1;}'
            'unsigned delay(unsigned d,unsigned r,unsigned a,uint16_t w,uint16_t c)'
            '{return captive_combat_move_delay(d,r,a,w,c);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        lib = ctypes.CDLL(str(library))
        ptr = ctypes.POINTER(ctypes.c_uint8)
        lib.profile.argtypes = lib.cost.argtypes = [ptr, ptr, ptr]
        lib.profile.restype = lib.cost.restype = ctypes.c_uint32
        lib.xp.argtypes = [ctypes.c_uint32, ctypes.c_uint8]
        lib.xp.restype = ctypes.c_uint32
        lib.weight.argtypes = [ptr, ctypes.POINTER(ctypes.c_uint16)]
        lib.weight.restype = ctypes.c_uint
        lib.delay.argtypes = [ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint16, ctypes.c_uint16]
        lib.delay.restype = ctypes.c_uint
        catalogue_weights = (ctypes.c_uint16 * 95)(*(int.from_bytes(
            image[base + 0x9e60 + i * 8:base + 0x9e62 + i * 8], "little") for i in range(95)))
        lib.catalogue.argtypes = [ptr, ctypes.POINTER(ctypes.c_uint16)]
        lib.catalogue.restype = ctypes.c_int
        weights = (ctypes.c_uint16 * 6)(*(int.from_bytes(
            image[base + 0x9e60 + i * 8:base + 0x9e62 + i * 8], "little") for i in range(6)))
        table = (ctypes.c_uint8 * 64).from_buffer_copy(scales)
        cls = (ctypes.c_uint8 * 6).from_buffer_copy(classes)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        for reg, val in ((UC_X86_REG_DS, 0xe3f), (UC_X86_REG_SS, 0x7000)):
            cpu.reg_write(reg, val)
        def call(addr, si, di):
            cpu.mem_write(0x7fffc, b"\x00\x01")
            for reg, val in ((UC_X86_REG_SP, 0xfffc), (UC_X86_REG_SI, si),
                             (UC_X86_REG_DI, di)):
                cpu.reg_write(reg, val)
            cpu.emu_start(addr, 0x100, count=2000)
            assert cpu.reg_read(UC_X86_REG_IP) == 0x100
        rng = random.Random(0x7f42)
        for kind in range(1, 114):
            for _ in range(16):
                raw = bytes((0, kind, rng.randrange(256), rng.randrange(256)))
                cpu.mem_write(base + 0xb000, raw)
                cpu.mem_write(base + 0x92c6, b"\x00\x00")
                call(0x5e95, 0, 0xb000)
                actual = int.from_bytes(cpu.mem_read(base + 0x92c6, 2), "little")
                buf = (ctypes.c_uint8 * 4).from_buffer_copy(raw)
                assert lib.catalogue(buf, catalogue_weights) == actual, (kind, raw, actual)
        profiles = 0
        for kind in range(1, 25):
            for variant in range(256):
                raw = bytes((0, kind, variant, rng.randrange(256)))
                cpu.mem_write(base + 0xb000, raw)
                cpu.mem_write(base + 0xc000, bytes(0x110))
                call(0x5d46, 0xb000, 0xc000)
                actual = int.from_bytes(cpu.mem_read(base + 0xb050, 2), "little")
                buf = (ctypes.c_uint8 * 4).from_buffer_copy(raw)
                assert lib.profile(buf, table, cls) == actual, (kind, variant)
                cpu.mem_write(base + 0x92c6, b"\x00\x00")
                call(0x5e95, 0, 0xb000)
                actual_weight = int.from_bytes(cpu.mem_read(base + 0x92c6, 2), "little")
                assert lib.weight(buf, weights) == actual_weight, (kind, variant, actual_weight)
                profiles += 1
        # Isolate the subtraction from the condition/display continuation.
        cpu.mem_write(0x8b79, b"\xc3")
        for _ in range(10000):
            raw = [bytes((0, rng.randrange(25), rng.randrange(256), rng.randrange(256)))
                   for _ in range(10)]
            droid = base + 0xc000
            cpu.mem_write(droid, bytes(0x110))
            initial = rng.randrange(0x1000000)
            cpu.mem_write(droid + 0x2a, initial.to_bytes(4, "little"))
            wisdom = rng.randrange(256)
            xp = rng.choice((rng.randrange(0xffffffff), 0xf8ffffff, 0xf8fffffe))
            cpu.mem_write(droid + 0x0b, bytes((wisdom,)))
            cpu.mem_write(droid + 0x22, xp.to_bytes(4, "little"))
            for slot, cur, prof in ((4, 0xd0, 0xf6), (5, 0xd4, 0xfa),
                                     (8, 0xe0, 0x106), (9, 0xe4, 0x10a)):
                if not raw[slot][1]:
                    continue
                cpu.mem_write(base + 0xb000, raw[slot])
                cpu.mem_write(base + 0xc200, bytes(0x110))
                call(0x5d46, 0xb000, 0xc200)
                current = cpu.mem_read(base + 0xb02a, 1)
                profile = cpu.mem_read(base + 0xb050, 2)
                cpu.mem_write(droid + cur, bytes(current))
                cpu.mem_write(droid + prof, bytes(profile))
            call(0x7f42, 0, 0xc000)
            actual = int.from_bytes(cpu.mem_read(droid + 0x2a, 4), "little")
            buf = (ctypes.c_uint8 * 40).from_buffer_copy(b"".join(raw))
            expected = max(0, initial - lib.cost(buf, table, cls))
            assert actual == expected, (actual, expected, raw)
            banks = sum(bool(cpu.mem_read(droid + offset, 1)[0]) for offset in (0xd0, 0xe0))
            actual_xp = int.from_bytes(cpu.mem_read(droid + 0x22, 4), "little")
            expected_xp = xp
            for _ in range(banks):
                expected_xp = lib.xp(expected_xp, wisdom)
            assert actual_xp == expected_xp, (hex(xp), wisdom, banks, hex(actual_xp), hex(expected_xp))
        # Isolate 7EED's scheduling policy from 7F42's state mutations.
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        cpu.reg_write(UC_X86_REG_DS, 0xe3f)
        cpu.reg_write(UC_X86_REG_SS, 0x7000)
        cpu.mem_write(0x7f42, bytes.fromhex("8b5534c3"))
        for _ in range(10000):
            active = rng.randrange(5)
            cpu.mem_write(base + 0x9293, bytes((active,)))
            expected = 1
            cases = []
            for d in range(4):
                result = rng.choice((0, 3, 6, 65535))
                weight, capacity = rng.randrange(65536), rng.randrange(65536)
                cases.append((result, weight, capacity))
                record = base + 0x8dc7 + d * 0x10e
                cpu.mem_write(record + 0x26, weight.to_bytes(2, "little"))
                cpu.mem_write(record + 0x28, capacity.to_bytes(2, "little"))
                cpu.mem_write(record + 0x34, result.to_bytes(2, "little"))
                expected = lib.delay(expected, result, active, weight, capacity)
            call(0x7eed, 0, 0)
            assert cpu.reg_read(UC_X86_REG_BX) == expected, (
                active, cases, cpu.reg_read(UC_X86_REG_BX), expected)
        # Compare the native continuation with real slot caches and 8B79.
        wrapper = Path(tmp) / "continuation.c"
        wrapper.write_text('''#include "captive_components.h"
#include <stdlib.h>
#include <string.h>
int move(const uint8_t *module, size_t size, uint8_t raw[40], uint32_t *energy,
         uint32_t *xp, uint8_t wisdom) {
    if (!combat_captive_configure_components(module, size)) return -1;
    Droid d = {0};
    d.chip_installed = d.captive_components_valid = true;
    d.energy = *energy >> 8;
    d.captive_energy_fraction = (uint8_t)*energy;
    d.xp = *xp;
    d.character_values[2] = wisdom;
    memcpy(d.captive_components, raw, 40);
    if (!combat_captive_move_energy(&d)) return -2;
    memcpy(raw, d.captive_components, 40);
    *energy = ((uint32_t)d.energy << 8) | d.captive_energy_fraction;
    *xp = d.xp;
    return d.captive_disabled;
}
int timing(const uint8_t *module, size_t size, const uint8_t raw[160],
           const uint32_t energy[4], const uint8_t ids[4]) {
    if (!combat_captive_configure_components(module, size)) return -1;
    GameState *gs = calloc(1, sizeof(*gs));
    if (!gs) return -1;
    gs->game_type = GAME_CAPTIVE;
    gs->captive_runtime_active = 1;
    for (unsigned i = 0; i < 4; ++i) {
        gs->droids[i].captive_components_valid = true;
        gs->droids[i].chip_installed = true;
        gs->droids[i].items[0] = ids[i];
        gs->droids[i].energy = energy[i] >> 8;
        gs->droids[i].captive_energy_fraction = (uint8_t)energy[i];
        memcpy(gs->droids[i].captive_components, raw + i * 40, 40);
    }
    unsigned delay = 0;
    int ok = combat_captive_movement_delay(gs, &delay);
    free(gs);
    return ok ? (int)delay : -1;
}
''')
        flags = ["-dynamiclib", "-undefined", "dynamic_lookup"] if sys.platform == "darwin" else ["-shared", "-fPIC"]
        continuation = Path(tmp) / "continuation.so"
        subprocess.run(["cc", *flags, "-I", str(root / "include"), str(wrapper),
                        str(root / "src/engine/captive_components.c"), "-o", str(continuation)], check=True)
        native_move = ctypes.CDLL(str(continuation)).move
        native_move.argtypes = [ptr, ctypes.c_size_t, ptr, ctypes.POINTER(ctypes.c_uint32),
                                ctypes.POINTER(ctypes.c_uint32), ctypes.c_uint8]
        native_move.restype = ctypes.c_int
        native_timing = ctypes.CDLL(str(continuation)).timing
        native_timing.argtypes = [ptr, ctypes.c_size_t, ptr, ctypes.POINTER(ctypes.c_uint32), ptr]
        native_timing.restype = ctypes.c_int
        module = (ctypes.c_uint8 * len(image)).from_buffer_copy(image)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        cpu.reg_write(UC_X86_REG_DS, 0xe3f)
        cpu.reg_write(UC_X86_REG_SS, 0x7000)
        for case in range(1000):
            droid = base + 0xc000
            cpu.mem_write(droid, bytes(0x110))
            raw = [bytes((0, rng.randrange(25), rng.randrange(256), rng.randrange(4, 60)))
                   for _ in range(10)]
            # Keep energy records charged through a condition refresh. The
            # separate disable/drop continuation needs a live dungeon map.
            raw = [bytes((r[0], r[1], r[2] | 0x10, r[3])) if 11 <= r[1] <= 20 else r
                   for r in raw]
            raw[1] = bytes((0, 1, 0, 30))  # Keep 8D69's second current positive.
            if case < 1000:
                first_droid = base + 0x8dc7
                cpu.mem_write(first_droid, bytes(0x110))
                cpu.mem_write(first_droid + 0x37, b"\x63")
                cpu.mem_write(first_droid + 0x96, b"".join(raw))
                for routine in (0x55d4, 0x55ed):
                    cpu.reg_write(UC_X86_REG_AX, 0)
                    call(routine, 0, 0)
                frame = int.from_bytes(cpu.mem_read(first_droid + 0x26, 2), "little")
                capacity = int.from_bytes(cpu.mem_read(first_droid + 0x28, 2), "little")
                weights_sum = sum(lib.weight((ctypes.c_uint8 * 4).from_buffer_copy(r), weights) for r in raw)
                assert frame == int.from_bytes(image[base + 0xa0e0:base + 0xa0e2], "little")
                assert capacity == weights_sum & 0xffff, (capacity, weights_sum)
            for slot, record in enumerate(raw):
                cpu.mem_write(droid + 0x96 + 4 * slot, record)
                if record[1]:
                    call(0x5d46, 0xc096 + 4 * slot, 0xc000)
            energy, xp, wisdom = rng.randrange(0x100000, 0x1000000), rng.randrange(0x1000000), rng.randrange(256)
            cpu.mem_write(droid + 0x2a, energy.to_bytes(4, "little"))
            cpu.mem_write(droid + 0x22, xp.to_bytes(4, "little"))
            cpu.mem_write(droid + 0x0b, bytes((wisdom,)))
            cpu.reg_write(UC_X86_REG_AX, 0)
            cpu.reg_write(UC_X86_REG_DX, 0)
            call(0x7f42, 0, 0xc000)
            records = (ctypes.c_uint8 * 40).from_buffer_copy(b"".join(raw))
            en, ex = ctypes.c_uint32(energy), ctypes.c_uint32(xp)
            disabled = native_move(module, len(image), records, ctypes.byref(en), ctypes.byref(ex), wisdom)
            actual_energy = int.from_bytes(cpu.mem_read(droid + 0x2a, 4), "little")
            actual_xp = int.from_bytes(cpu.mem_read(droid + 0x22, 4), "little")
            actual_disabled = int.from_bytes(cpu.mem_read(droid + 0x32, 2), "little") == 2
            assert (en.value, ex.value, bool(disabled)) == (actual_energy, actual_xp, actual_disabled), (
                case, en.value, actual_energy, ex.value, actual_xp, disabled, actual_disabled, raw)
            actual_raw = bytes(cpu.mem_read(droid + 0x96, 40))
            for slot in range(10):
                a, b = bytes(records)[4 * slot:4 * slot + 4], actual_raw[4 * slot:4 * slot + 4]
                if 11 <= raw[slot][1] <= 20:
                    assert (a[0], a[1], a[2] & 0xe0, a[3] & 0x3f) == (
                        b[0], b[1], b[2] & 0xe0, b[3] & 0x3f), (case, slot, a, b)
                else:
                    assert a == b, (case, slot, a, b, raw)
        for case in range(250):
            records = []
            ids = (ctypes.c_uint8 * 4)(*(rng.choice((0, 48, 55, 128, 129)) for _ in range(4)))
            energies = (ctypes.c_uint32 * 4)(*(rng.randrange(0x100000, 0x1000000) for _ in range(4)))
            for d in range(4):
                raw = [bytes((0, rng.randrange(25), rng.randrange(256), rng.randrange(4, 60)))
                       for _ in range(10)]
                raw[1] = bytes((0, 1, 0, 30))
                if rng.randrange(4) == 0:
                    raw[1] = bytes(4)
                    energies[d] = 0
                elif rng.randrange(4) == 0:
                    energies[d] = 0
                raw = [bytes((r[0], r[1], r[2] | 0x10, r[3])) if 11 <= r[1] <= 20 else r for r in raw]
                records.append(b"".join(raw))
                droid = base + 0x8dc7 + d * 0x10e
                uoff = 0x8dc7 + d * 0x10e
                cpu.mem_write(droid, bytes(0x110))
                carried_kind = {0: 0, 48: 91, 55: 99, 128: 92, 129: 93}[ids[d]]
                cpu.mem_write(droid + 0x37, bytes((carried_kind,)))
                for slot, record in enumerate(raw):
                    cpu.mem_write(droid + 0x96 + 4 * slot, record)
                    if record[1]:
                        call(0x5d46, uoff + 0x96 + 4 * slot, uoff)
                for routine in (0x55d4, 0x55ed):
                    cpu.reg_write(UC_X86_REG_AX, d)
                    call(routine, 0, 0)
                cpu.mem_write(droid + 0x2a, energies[d].to_bytes(4, "little"))
                if not energies[d]:
                    # 63D7 marks a framed droid without current as status 1.
                    cpu.mem_write(droid + 0x32, b"\x01\x00")
            cpu.mem_write(base + 0x9293, b"\x04")
            call(0x7eed, 0, 0)
            rawbuf = (ctypes.c_uint8 * 160).from_buffer_copy(b"".join(records))
            actual = cpu.reg_read(UC_X86_REG_BX)
            assert native_timing(module, len(image), rawbuf, energies, ids) == actual, (case, actual)
        print(f"{profiles} profiles/weights, 10000 energy/XP, 10000 timing, 1000 live continuations and 250 party delays matched")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Compare supported multi-droid passage hits with local CAPPO execution."""
import argparse
import ctypes as c
from pathlib import Path
import random
import subprocess
import sys
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_DS,
    UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_IP,
    UC_X86_REG_EFLAGS)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


WRAPPER = r"""
#include "captive_actor.h"
#include <stdlib.h>
__attribute__((visibility("default")))
int run(const uint8_t *module, size_t size, unsigned facing, const uint8_t *order,
        uint8_t inactive, uint8_t selector, uint16_t damage, uint16_t *random,
        const uint8_t *names, const uint8_t *factors, const uint32_t *energy,
    const uint32_t *xp, uint8_t source_type, uint8_t source_variant,
        uint8_t *slots, uint32_t *result_xp, uint8_t *disabled,
        uint8_t *forced, uint32_t *disable_energy, uint16_t *pending,
        uint8_t *drops, uint8_t *drop_count, uint8_t limit) {
    CaptiveDungeonRuntime runtime = {0};
    CaptivePlacementParty party = {.facing = facing, .inactive_mask = inactive};
    CaptiveDeathRewards rewards = {0};
    CaptivePlacementPartyHit hit = {.module = module, .module_size = size,
                                    .runtime = &runtime, .party = &party};
    if (!combat_captive_configure_components(module, size)) return -1;
    memcpy(party.order, order, 4);
    runtime.combat_random = *random;
    runtime.forced_component_disable = *forced != 0;
    for (unsigned i = 0; i < 4; ++i) {
        Droid *d = &hit.droids[i];
        memcpy(d->name, names + 4*i, 4);
        d->character_values[1] = factors[i];
        d->chip_installed = d->captive_components_valid = true;
        d->captive_disabled = (inactive & (1u << i)) != 0;
        d->energy = energy[i] >> 8;
        d->captive_energy_fraction = (uint8_t)energy[i];
        d->xp = xp[i];
        memcpy(d->captive_components, slots + 40*i, 40);
        rewards.party[i].xp = xp[i];
    }
    int ok = captive_placement_party_hit(&hit, selector, damage, source_type,
                                         source_variant, &rewards);
    GameState *gs = calloc(1, sizeof(*gs));
    if (!gs) return -1;
    gs->game_type = GAME_CAPTIVE;
    gs->captive_runtime_active = true;
    gs->num_levels = 1;
    gs->party_x = gs->party_y = 10;
    gs->levels[0].cells[10][10].captive_code = 0x20;
    unsigned first = CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY - limit;
    gs->captive_floor_component_count = first;
    memcpy(gs->droids, hit.droids, sizeof(hit.droids));
    for (unsigned i = 0; i < 4; ++i) {
        pending[i] = hit.droids[i].captive_pending_drop_mask;
        if (inactive & (1u << i)) gs->droids[i].captive_drop_resolved = true;
    }
    combat_captive_resolve_disabled(gs);
    *drop_count = (uint8_t)(gs->captive_floor_component_count - first);
    for (unsigned i = 0; i < *drop_count; ++i)
        memcpy(drops + 4*i, gs->captive_floor_components[first + i].raw, 4);
    *random = runtime.combat_random;
    *forced = runtime.forced_component_disable;
    for (unsigned i = 0; i < 4; ++i) {
        memcpy(slots + 40*i, gs->droids[i].captive_components, 40);
        result_xp[i] = gs->droids[i].xp;
        disabled[i] = gs->droids[i].captive_disabled;
        disable_energy[i] = gs->droids[i].captive_disable_energy;
    }
    free(gs);
    return ok;
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        source, library = Path(tmp) / "hit.c", Path(tmp) / "hit.so"
        source.write_text(WRAPPER)
        strip = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
        subprocess.run(["cc", "-shared", "-fPIC", "-fvisibility=hidden",
            "-ffunction-sections", strip, "-I", str(root / "include"), str(source),
            str(root / "src/engine/captive_actor.c"),
            str(root / "src/engine/captive_components.c"),
            str(root / "src/data/captive_cappo_spawn_data.c"), "-o", str(library)], check=True)
        run = c.CDLL(str(library)).run
        byte, word, dword = c.c_uint8, c.c_uint16, c.c_uint32
        bp, wp, dp = c.POINTER(byte), c.POINTER(word), c.POINTER(dword)
        run.argtypes = [bp, c.c_size_t, c.c_uint, bp, byte, byte, word, wp,
                        bp, bp, dp, dp, byte, byte, bp, dp, bp, bp, dp, wp, bp, bp, byte]
        module = (byte * len(image)).from_buffer_copy(image)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        base = 0xe3f0
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_SS, 0x7000)):
            cpu.reg_write(reg, value)

        def call(offset):
            cpu.mem_write(0x7fffc, b"\x00\x01")
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(offset, 0x100, count=5000)
            assert cpu.reg_read(UC_X86_REG_IP) == 0x100

        disabled = []
        transfers = []
        rejected = []
        limit = [40]
        def return_from_call(uc):
            sp = uc.reg_read(UC_X86_REG_SP)
            ret = int.from_bytes(uc.mem_read(0x70000 + sp, 2), "little")
            uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            uc.reg_write(UC_X86_REG_IP, ret)

        def observe_disable(uc, *_):
            if uc.mem_read(base + 0x92ae, 1)[0]:
                return
            di = uc.reg_read(UC_X86_REG_DI)
            index = (di - 0x8dc7) // 0x10e
            assert 0 <= index < 4 and di == 0x8dc7 + index * 0x10e
            disabled.append((index, int.from_bytes(uc.mem_read(base + di + 0x2a, 4), "little")))

        def place_transfer(uc, *_):
            success = len(transfers) < limit[0]
            if success:
                transfers.append(b"\0" + bytes(uc.mem_read(base + 0x92d6, 3)))
            else:
                rejected.append(True)
            flags = uc.reg_read(UC_X86_REG_EFLAGS)
            uc.reg_write(UC_X86_REG_EFLAGS, flags | 0x40 if success else flags & ~0x40)
            return_from_call(uc)

        def skip_draw(uc, *_):
            sp = uc.reg_read(UC_X86_REG_SP)
            ret = int.from_bytes(uc.mem_read(0x70000 + sp, 2), "little")
            uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            uc.reg_write(UC_X86_REG_IP, ret)

        cpu.hook_add(UC_HOOK_CODE, observe_disable, begin=0x835a, end=0x835a)
        cpu.hook_add(UC_HOOK_CODE, place_transfer, begin=0x71a6, end=0x71a6)
        cpu.hook_add(UC_HOOK_CODE, lambda uc, *_: return_from_call(uc),
                     begin=0x56ba, end=0x56ba)
        cpu.hook_add(UC_HOOK_CODE, skip_draw, begin=0xa029, end=0xa029)
        calls = []
        cpu.hook_add(UC_HOOK_CODE, lambda uc, *_: calls.append(uc.reg_read(UC_X86_REG_AX)), begin=0x8c3d, end=0x8c3d)
        rng = random.Random(0x89338c3d)
        checked = multi = disables = forced_transfers = second_slots = rejections = 0
        for case in range(1200):
            facing = rng.randrange(4)
            order = list(range(4))
            rng.shuffle(order)
            inactive = rng.randrange(16)
            selector = rng.randrange(16)
            damage = rng.choice((0x2104, 0x0404, 0x11f1, 0xffff))
            source_type = rng.choice((0, 0x67, 0x70, ord("n"), ord("h")))
            source_variant = rng.randrange(4)
            seed = rng.randrange(65536)
            limit[0] = rng.randrange(41)
            names = bytes(v for _ in range(4) for v in (65, 66, rng.choice((65, 110, 104)), 0))
            factors = bytes(rng.randrange(3, 16) for _ in range(4))
            energy = [rng.randrange(0x100000, 0xffffff) for _ in range(4)]
            xp = [rng.randrange(0x100000) for _ in range(4)]
            raw = bytearray()
            for _ in range(4):
                for slot in range(10):
                    kind = rng.randrange(11, 21) if slot == 1 else rng.randrange(1, 25)
                    raw.extend((0, kind, rng.randrange(256), rng.randrange(65, 256) | 1))
            slots = (byte * 160).from_buffer_copy(raw)
            result_xp, result_disabled = (dword * 4)(), (byte * 4)()
            result_energy = (dword * 4)()
            pending, drops, drop_count = (word * 4)(), (byte * 168)(), byte()
            state = word(seed)
            forced = byte(0)
            accepted = run(module, len(image), facing, (byte * 4)(*order), inactive,
                selector, damage, c.byref(state), (byte * 16).from_buffer_copy(names),
                (byte * 4).from_buffer_copy(factors), (dword * 4)(*energy),
                (dword * 4)(*xp), source_type, source_variant, slots, result_xp,
                result_disabled, c.byref(forced), result_energy, pending, drops,
                c.byref(drop_count), limit[0])
            assert accepted >= 0
            resolved = [0] * 4
            for i, slot in enumerate(order):
                resolved[slot] = image[base + 0x5e28 + 4*facing + i]
            cpu.mem_write(base + 0x5e38, bytes(resolved))
            cpu.mem_write(base + 0x5e80, bytes((20, 0, 12, 0)))
            cpu.mem_write(base + 0x8d7b, b"\0\0")
            cpu.mem_write(base + 0x92ae, b"\0")
            cpu.mem_write(base + 0x92f8, seed.to_bytes(2, "little"))
            for i in range(4):
                droid = 0x8dc7 + i * 0x10e
                cpu.mem_write(base + droid, bytes(0x10e))
                cpu.mem_write(base + droid, names[4*i:4*i+4])
                cpu.mem_write(base + droid + 0x0a, bytes((factors[i],)))
                cpu.mem_write(base + droid + 0x22, xp[i].to_bytes(4, "little"))
                cpu.mem_write(base + droid + 0x2a, energy[i].to_bytes(4, "little"))
                cpu.mem_write(base + droid + 0x32, (2 if inactive & (1 << i) else 0).to_bytes(2, "little"))
                for j in range(10):
                    cpu.mem_write(base + droid + 0x96 + 4*j, bytes(raw[40*i+4*j:40*i+4*j+4]))
                    cpu.reg_write(UC_X86_REG_SI, droid + 0x96 + 4*j)
                    cpu.reg_write(UC_X86_REG_DI, droid)
                    call(0x5d46)
                # Cache construction can change energy; supply the chosen live value.
                cpu.mem_write(base + droid + 0x2a, energy[i].to_bytes(4, "little"))
            cpu.mem_write(base + 0xb000, bytes((20, 12, source_type, source_variant, 0, selector)) +
                          damage.to_bytes(2, "little"))
            cpu.reg_write(UC_X86_REG_DI, 0xb000)
            disabled.clear()
            transfers.clear()
            rejected.clear()
            calls.clear()
            call_sp = 0x7fffc
            cpu.mem_write(call_sp, b"\x00\x01")
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            cpu.reg_write(UC_X86_REG_AX, 0)
            cpu.emu_start(0x8933, 0x100, count=30000)
            assert cpu.reg_read(UC_X86_REG_IP) == 0x100
            assert bytes(drops[:4*drop_count.value]) == b"".join(transfers), (
                case, bytes(drops[:4*drop_count.value]).hex(), b"".join(transfers).hex())
            # A selector with no matching active droid returns false in the adapter.
            actual_slots, actual_xp = bytearray(), []
            for i in range(4):
                droid = base + 0x8dc7 + i * 0x10e
                actual_slots.extend(cpu.mem_read(droid + 0x96, 40))
                actual_xp.append(int.from_bytes(cpu.mem_read(droid + 0x22, 4), "little"))
            actual_random = int.from_bytes(cpu.mem_read(base + 0x92f8, 2), "little")
            actual_forced = cpu.mem_read(base + 0x92ae, 1)[0] != 0
            assert bool(accepted) == bool(calls), (case, accepted, calls)
            assert (bytes(slots) == actual_slots and list(result_xp) == actual_xp and
                    state.value == actual_random and bool(forced.value) == actual_forced and
                    list(result_disabled) == [bool(inactive & (1 << i)) or
                                              any(d == i for d, _ in disabled) for i in range(4)] and
                    list(result_energy) == [next((e for d, e in disabled if d == i), 0)
                                            for i in range(4)]), (
                case, facing, order, inactive, selector, hex(damage), accepted,
                list(result_xp), actual_xp, state.value, actual_random, forced.value, actual_forced,
                list(result_disabled), bytes(slots) == actual_slots)
            checked += 1
            disables += len(disabled)
            forced_transfers += sum(bool(mask) for mask in pending)
            second_slots += sum(bool(mask & 2) for mask in pending)
            rejections += len(rejected)
            multi += sum(a != b for a, b in zip(xp, actual_xp)) > 1
        assert checked > 100 and multi > 0 and disables > 0 and forced_transfers > 0
        assert second_slots > 0 and rejections > 0
        print(f"CAPPO party components verified: {checked} cases, {multi} multi-droid hits, "
              f"{disables} disable transitions, {forced_transfers} forced transfers, "
              f"{second_slots} second-slot continuations, {rejections} rejected placements")


if __name__ == "__main__":
    main()

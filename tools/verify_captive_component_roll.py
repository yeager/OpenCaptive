#!/usr/bin/env python3
"""Compare CAPPO 8D10 component damage rolls with the native calculation."""
import argparse
import ctypes
from pathlib import Path
import random
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_BP,
    UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_IP, UC_X86_REG_AX,
    UC_X86_REG_BX, UC_X86_REG_DI, UC_X86_REG_SI, UC_X86_REG_SS, UC_X86_REG_SP)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        source, library = Path(tmp) / "roll.c", Path(tmp) / "roll.so"
        source.write_text('#include "captive_combat_math.h"\n'
            'int roll(uint16_t b,uint16_t c,uint16_t d,uint16_t r,uint16_t*v)'
            '{return captive_combat_component_roll(b,c,d,r,v);}'
            'int start(uint16_t*r,uint8_t*s){return captive_combat_component_start(r,s);}'
            'void prep(uint16_t a,uint16_t c,uint16_t d,uint8_t s,uint8_t t,'
            'uint8_t f,uint8_t p,uint8_t g,uint16_t*b,uint16_t*x,uint16_t*y)'
            '{captive_combat_component_prepare(a,c,d,s,t,f,p,g,b,x,y);}'
            'int profile(uint8_t*r,uint8_t*s,uint8_t*c,uint8_t*f,uint8_t*p)'
            '{return captive_combat_slot_profile(r,s,c,f,p);}'
            'int target(uint8_t (*r)[4],uint8_t*s,uint8_t*t,uint8_t n,uint8_t f,'
            'uint16_t w,uint16_t*z,uint8_t*b,CaptiveComponentTarget*v)'
            '{return captive_combat_component_target((const uint8_t (*)[4])r,s,t,10,n,f,w,z,b,v);}'
            'int apply(uint8_t (*r)[4],uint8_t*s,uint8_t*t,uint8_t n,uint8_t f,'
            'uint16_t w,uint32_t e,uint16_t*z,uint8_t*b,uint32_t*x,uint8_t*c,_Bool*h)'
            '{return captive_combat_component_apply(r,s,t,10,n,f,w,e,z,b,x,c,h,0);}'
            'unsigned offset(uint8_t a,uint8_t b){return captive_combat_scratch_offset(a,b);}'
            'int disable(uint8_t c,uint32_t e){'
            'return captive_combat_should_disable(0,c,e);}')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        native = ctypes.CDLL(str(library)).roll
        native.argtypes = [ctypes.c_uint16] * 4 + [ctypes.POINTER(ctypes.c_uint16)]
        start = ctypes.CDLL(str(library)).start
        start.argtypes = [ctypes.POINTER(ctypes.c_uint16), ctypes.POINTER(ctypes.c_uint8)]
        prep = ctypes.CDLL(str(library)).prep
        prep.argtypes = [ctypes.c_uint16] * 3 + [ctypes.c_uint8] * 5 + [
            ctypes.POINTER(ctypes.c_uint16)] * 3
        profile = ctypes.CDLL(str(library)).profile
        profile.argtypes = [ctypes.POINTER(ctypes.c_uint8)] * 5
        class Target(ctypes.Structure):
            _fields_ = [("slot", ctypes.c_uint8), ("bp", ctypes.c_uint16),
                        ("cx", ctypes.c_uint16), ("dx", ctypes.c_uint16)]
        target = ctypes.CDLL(str(library)).target
        target.argtypes = [ctypes.c_void_p] * 3 + [ctypes.c_uint8] * 2 + [
            ctypes.c_uint16, ctypes.POINTER(ctypes.c_uint16), ctypes.c_void_p,
            ctypes.POINTER(Target)]
        apply = ctypes.CDLL(str(library)).apply
        apply.argtypes = target.argtypes[:6] + [ctypes.c_uint32] + target.argtypes[6:-1] + [
            ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_uint8),
            ctypes.POINTER(ctypes.c_bool)]
        offset = ctypes.CDLL(str(library)).offset
        offset.argtypes = [ctypes.c_uint8, ctypes.c_uint8]
        offset.restype = ctypes.c_uint
        disable = ctypes.CDLL(str(library)).disable
        disable.argtypes = [ctypes.c_uint8, ctypes.c_uint32]
        def shifted_strength(strength, third):
            at = base + (0x12da if third == ord("n") else 0x12ca)
            return strength >> (int.from_bytes(image[at:at+2], "little") & 31)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000)):
            cpu.reg_write(reg, value)
        stops = []
        def stop(uc, address, _size, _data):
            if address in (0x18d5c, 0x18d60):
                stops.append(address)
                uc.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, stop, begin=0x18d5c, end=0x18d60)
        rng = random.Random(0x8d10)
        for _ in range(10000):
            bp = rng.randrange(65536)
            cx = rng.randrange(65536)
            dx = rng.randrange(65536)
            seed = rng.randrange(65536)
            damage = ctypes.c_uint16()
            accepted = native(bp, cx, dx, seed, ctypes.byref(damage))
            cpu.mem_write(0x392f8, seed.to_bytes(2, "little"))
            for reg, value in ((UC_X86_REG_BP, bp), (UC_X86_REG_CX, cx), (UC_X86_REG_DX, dx)):
                cpu.reg_write(reg, value)
            stops.clear()
            cpu.emu_start(0x18d10, 0x19000, count=100)
            assert stops
            actual_seed = int.from_bytes(cpu.mem_read(0x392f8, 2), "little")
            actual = cpu.reg_read(UC_X86_REG_CX)
            assert bool(accepted) == (stops[0] == 0x18d5c), (bp, cx, dx)
            assert seed == actual_seed and (not accepted or damage.value == actual), (
                bp, cx, dx, seed, damage.value, actual)
        # 5D46 builds the slot profile later read by 8CD3.
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        base = 0xe3f0
        scales = (ctypes.c_uint8 * 64).from_buffer_copy(image[base + 0x9ba8:base + 0x9be8])
        for reg, value in ((UC_X86_REG_DS, 0xe3f), (UC_X86_REG_SS, 0x7000)):
            cpu.reg_write(reg, value)
        for _ in range(10000):
            raw = bytes((0, rng.randrange(1, 25), rng.randrange(256), rng.randrange(256)))
            cpu.mem_write(base + 0xb000, raw + bytes(0x54))
            cpu.mem_write(base + 0xc000, bytes(0x110))
            cpu.mem_write(0x7fffc, b"\x00\x01")
            for reg, value in ((UC_X86_REG_SI, 0xb000), (UC_X86_REG_DI, 0xc000),
                               (UC_X86_REG_SP, 0xfffc)):
                cpu.reg_write(reg, value)
            cpu.emu_start(0x5d46, 0x100, count=500)
            assert cpu.reg_read(UC_X86_REG_IP) == 0x100
            c, f, p = (ctypes.c_uint8() for _ in range(3))
            native_raw = (ctypes.c_uint8 * 4).from_buffer_copy(raw)
            assert profile(native_raw, scales, ctypes.byref(c), ctypes.byref(f), ctypes.byref(p))
            actual = tuple(cpu.mem_read(base + 0xb000 + offset, 1)[0]
                           for offset in (0x2b, 0x52, 0x53))
            assert (c.value, f.value, p.value) == actual, (
                raw, (c.value, f.value, p.value), actual)
        # 8C85 through 8D0F selects a slot and prepares the roll registers.
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        for reg, value in ((UC_X86_REG_DS, 0xe3f), (UC_X86_REG_SS, 0x7000)):
            cpu.reg_write(reg, value)
        steps = (ctypes.c_uint8 * 10).from_buffer_copy(image[base+0x9c48:base+0x9c52])
        stops = []
        stop_at_roll = [True]
        def target_stop(uc, *_):
            if stop_at_roll[0]:
                stops.append(True)
                uc.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, target_stop, begin=0x8d10, end=0x8d10)
        for _ in range(10000):
            raw = [(0, rng.randrange(25),
                    rng.randrange(256), rng.randrange(256)) for _ in range(10)]
            name, factor, strength, seed = (rng.randrange(65, 91), rng.randrange(3, 16),
                                             rng.randrange(65536), rng.randrange(65536))
            third, fourth = rng.choice(((0, rng.randrange(256)), (65, 0),
                                        (ord("h"), 0), (ord("n"), 0)))
            scratch_at = 0xa4c5 + offset(third, fourth)
            assert scratch_at == 0xa4c5 + (16 * fourth if not third else 0)
            scratch_bytes = bytes(rng.randrange(10) for _ in range(16))
            scratch = (ctypes.c_uint8 * 16).from_buffer_copy(scratch_bytes)
            slots = ((ctypes.c_uint8 * 4) * 10)(*((ctypes.c_uint8 * 4)(*r) for r in raw))
            state, result = ctypes.c_uint16(seed), Target()
            accepted = target(slots, scales, steps, name, factor, shifted_strength(strength, third),
                              ctypes.byref(state), scratch, ctypes.byref(result))
            droid = 0x8dc7
            cpu.mem_write(base+droid, bytes(0x110))
            cpu.mem_write(base+droid, bytes([name, 65, third, fourth]))
            cpu.mem_write(base+droid+0x0a, bytes([factor]))
            cpu.mem_write(base+droid+0x32, b"\x02\x00")
            for i, record in enumerate(raw):
                if record[1]:
                    cpu.mem_write(base+droid+0x96+4*i, bytes(record))
            for i, record in enumerate(raw):
                if record[1]:
                    cpu.mem_write(0x7fffc, b"\x00\x01")
                    for reg, value in ((UC_X86_REG_SI, droid+0x96+4*i),
                                       (UC_X86_REG_DI, droid), (UC_X86_REG_SP, 0xfffc)):
                        cpu.reg_write(reg, value)
                    cpu.emu_start(0x5d46, 0x100, count=500)
            cpu.mem_write(base+scratch_at, scratch_bytes)
            cpu.mem_write(base+0x92f8, seed.to_bytes(2, "little"))
            cpu.mem_write(base+0x8d77, b"\0\0")
            cpu.mem_write(base+0x92ae, b"\0")
            cpu.mem_write(0x7fffc, b"\x00\x01")
            for reg, value in ((UC_X86_REG_DI, droid), (UC_X86_REG_AX, 0),
                               (UC_X86_REG_CX, strength), (UC_X86_REG_SP, 0xfffc)):
                cpu.reg_write(reg, value)
            stops.clear()
            cpu.emu_start(0x8c3d, 0x100, count=2000)
            assert bool(accepted) == bool(stops), (raw, accepted, stops, cpu.reg_read(UC_X86_REG_IP))
            if accepted:
                actual = tuple(cpu.reg_read(reg) for reg in
                               (UC_X86_REG_BP, UC_X86_REG_CX, UC_X86_REG_DX))
                assert (result.bp, result.cx, result.dx) == actual, (
                    raw, (result.bp, result.cx, result.dx), actual)
                assert cpu.reg_read(UC_X86_REG_SI) == droid + 0x96 + 4*result.slot
                assert state.value == int.from_bytes(cpu.mem_read(base+0x92f8, 2), "little")
                assert bytes(scratch) == bytes(cpu.mem_read(base+scratch_at, 16))
        # Compare the complete supported continuation, including
        # packed condition and 7FDC experience. Stop if CAPPO disables.
        stop_at_roll[0] = False
        disabled = []
        def stop_disabled(uc, *_):
            disabled.append(True)
            uc.emu_stop()
        cpu.hook_add(UC_HOOK_CODE, stop_disabled, begin=0x835a, end=0x835a)
        resolved = energy_hits = disables = low_energy_conditions = 0
        pending_forced = False
        special_names = forced_hits = 0
        cpu.mem_write(base+0x92ae, b"\0")
        for case_index in range(10000):
            raw = [(0, rng.randrange(1, 25),
                    rng.randrange(256), rng.randrange(1, 256)) for _ in range(10)]
            name, factor, strength, seed, initial_xp, energy = (65, 4, rng.randrange(65536),
                rng.randrange(65536), rng.randrange(0xf9000000), rng.randrange(0x10000, 0x1000000))
            if case_index >= 5000:
                raw = [(0, 0, 0, 0)] * 10
                raw[1] = (0, rng.randrange(11, 21), rng.randrange(256), rng.randrange(1, 17))
                strength = rng.randrange(1, 2048)
            third, fourth = rng.choice(((0, rng.randrange(256)), (65, 0),
                                        (ord("h"), 0), (ord("n"), 0)))
            scratch_at = 0xa4c5 + offset(third, fourth)
            scratch_bytes = bytes(rng.randrange(10) for _ in range(16))
            scratch = (ctypes.c_uint8 * 16).from_buffer_copy(scratch_bytes)
            slots = ((ctypes.c_uint8 * 4) * 10)(*((ctypes.c_uint8 * 4)(*r) for r in raw))
            state, xp = ctypes.c_uint16(seed), ctypes.c_uint32(initial_xp)
            probe_state, probe_target = ctypes.c_uint16(seed), Target()
            probe_scratch = (ctypes.c_uint8 * 16).from_buffer_copy(scratch_bytes)
            native_strength = shifted_strength(strength, third)
            has_target = target(slots, scales, steps, name, factor, native_strength,
                                ctypes.byref(probe_state), probe_scratch, ctypes.byref(probe_target))
            second = ctypes.c_uint8()
            rolled = ctypes.c_bool()
            accepted = apply(slots, scales, steps, name, factor, native_strength, energy,
                             ctypes.byref(state), scratch, ctypes.byref(xp), ctypes.byref(second),
                             ctypes.byref(rolled))
            if third == ord("h"):
                pending_forced = True
            if third in (ord("h"), ord("n")) and accepted:
                special_names += 1
            if pending_forced and rolled.value:
                second.value = 0
                pending_forced = False
                forced_hits += 1
            cpu.mem_write(base+droid, bytes(0x110))
            cpu.mem_write(base+droid, bytes([name, 65, third, fourth]))
            cpu.mem_write(base+droid+0x0a, bytes([factor]))
            for i, record in enumerate(raw):
                cpu.mem_write(base+droid+0x96+4*i, bytes(record))
            for i in range(10):
                if not raw[i][1]:
                    continue
                cpu.mem_write(0x7fffc, b"\x00\x01")
                for reg, value in ((UC_X86_REG_SI, droid+0x96+4*i),
                                   (UC_X86_REG_DI, droid), (UC_X86_REG_SP, 0xfffc)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x5d46, 0x100, count=500)
            cpu.mem_write(base+droid+0x22, initial_xp.to_bytes(4, "little"))
            cpu.mem_write(base+droid+0x2a, energy.to_bytes(4, "little"))
            cpu.mem_write(base+scratch_at, scratch_bytes)
            cpu.mem_write(base+0x92f8, seed.to_bytes(2, "little"))
            cpu.mem_write(base+0x8d77, b"\0\0")
            cpu.mem_write(0x7fffc, b"\x00\x01")
            for reg, value in ((UC_X86_REG_DI, droid), (UC_X86_REG_AX, 0),
                               (UC_X86_REG_CX, strength), (UC_X86_REG_SP, 0xfffc)):
                cpu.reg_write(reg, value)
            disabled.clear()
            cpu.emu_start(0x8c3d, 0x100, count=3000)
            if accepted:
                if has_target and 11 <= raw[probe_target.slot][1] <= 20:
                    energy_hits += 1
                    if probe_target.slot == 1 and 0 < second.value < 4 and slots[1][3] & 63 == 0:
                        low_energy_conditions += 1
                if disabled:
                    assert cpu.reg_read(UC_X86_REG_IP) == 0x835a
                    disables += 1
                    # The hook stops before 8B69 clears the forced flag.
                    cpu.mem_write(base+0x92ae, b"\0")
                else:
                    assert cpu.reg_read(UC_X86_REG_IP) == 0x100
                assert bool(disabled) == bool(disable(second.value, energy)), (
                    raw, strength, third, bytes(slots[1]), second.value, bool(disabled))
                assert bytes(slots) == bytes(cpu.mem_read(base+droid+0x96, 40))
                actual_xp = int.from_bytes(cpu.mem_read(base+droid+0x22, 4), "little")
                assert xp.value == actual_xp, (initial_xp, strength, xp.value, actual_xp)
                assert state.value == int.from_bytes(cpu.mem_read(base+0x92f8, 2), "little")
                assert bytes(scratch) == bytes(cpu.mem_read(base+scratch_at, 16))
                resolved += 1
        assert resolved > 1000 and energy_hits > 1000 and disables > 0 and low_energy_conditions > 0, (
            resolved, energy_hits, disables, low_energy_conditions)
        assert special_names > 1000 and forced_hits > 0
        # 8CD3 prepares BP, CX and DX after the experience update.
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        base = 0xe3f0
        cpu.reg_write(UC_X86_REG_DS, 0xe3f)
        cpu.hook_add(UC_HOOK_CODE, lambda uc, *_: uc.emu_stop(), begin=0x8d10, end=0x8d10)
        for _ in range(10000):
            ax, strength, dx = (rng.randrange(65536) for _ in range(3))
            slot, condition, factor, protection, droid_factor = (rng.randrange(256) for _ in range(5))
            cpu.mem_write(base + 0xb02b, bytes([slot]))
            cpu.mem_write(base + 0xb052, bytes([factor, protection]))
            cpu.mem_write(base + 0xc000, bytes([condition]))
            cpu.mem_write(base + 0xc00a, bytes([droid_factor]))
            for reg, value in ((UC_X86_REG_AX, ax), (UC_X86_REG_CX, strength),
                               (UC_X86_REG_DX, dx), (UC_X86_REG_SI, 0xb000),
                               (UC_X86_REG_DI, 0xc000)):
                cpu.reg_write(reg, value)
            cpu.emu_start(0x8cd3, 0x8d10, count=100)
            bp, cx, out_dx = (ctypes.c_uint16() for _ in range(3))
            prep(ax, strength, dx, slot, condition, factor, protection, droid_factor,
                 ctypes.byref(bp), ctypes.byref(cx), ctypes.byref(out_dx))
            actual = tuple(cpu.reg_read(reg) for reg in
                           (UC_X86_REG_BP, UC_X86_REG_CX, UC_X86_REG_DX))
            assert (bp.value, cx.value, out_dx.value) == actual, (
                ax, strength, dx, slot, condition, actual, bp.value, cx.value, out_dx.value)
        # 8C3D calls 8678 before constructing the mutable A4C5 table.
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0, image)
        base = 0xe3f0
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_SS, 0x7000)):
            cpu.reg_write(reg, value)
        cpu.hook_add(UC_HOOK_CODE, lambda uc, *_: uc.emu_stop(), begin=0x8cc4, end=0x8cc4)
        for _ in range(10000):
            seed = rng.randrange(65536)
            raw = bytes(rng.randrange(256) for _ in range(24))
            scratch = (ctypes.c_uint8 * 24).from_buffer_copy(raw)
            state = ctypes.c_uint16(seed)
            slot = start(ctypes.byref(state), scratch)
            cpu.mem_write(base + 0xa4c5, raw)
            cpu.mem_write(base + 0x92f8, seed.to_bytes(2, "little"))
            cpu.mem_write(base + 0x8d77, b"\0\0")
            cpu.mem_write(base + 0x8dc9, b"\x01\0")
            for reg, value in ((UC_X86_REG_DI, 0x8dc7), (UC_X86_REG_AX, 0),
                               (UC_X86_REG_CX, 100), (UC_X86_REG_SP, 0xfffc)):
                cpu.reg_write(reg, value)
            cpu.mem_write(0x7fffc, b"\x00\x01")
            cpu.emu_start(0x8c3d, 0x100, count=500)
            assert cpu.reg_read(UC_X86_REG_IP) == 0x8cc4
            actual_seed = int.from_bytes(cpu.mem_read(base + 0x92f8, 2), "little")
            assert state.value == actual_seed and slot == cpu.reg_read(UC_X86_REG_BX), (
                seed, state.value, actual_seed, slot, cpu.reg_read(UC_X86_REG_BX), raw.hex(),
                bytes(cpu.mem_read(base + 0xa4c5, 24)).hex())
            assert bytes(scratch) == bytes(cpu.mem_read(base + 0xa4c5, 24))
    print(f"CAPPO component profiles, targets, preparation and rolls verified; "
          f"{resolved} supported hits matched, including {energy_hits} energy records "
          f"{disables} disable transitions, {low_energy_conditions} low-bit conditions "
          f"and {forced_hits} forced name hits")


if __name__ == "__main__":
    main()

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
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
    UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_IP)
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
            'uint32_t xp(uint32_t x,uint8_t w){return captive_combat_movement_xp(x,w);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        lib = ctypes.CDLL(str(library))
        ptr = ctypes.POINTER(ctypes.c_uint8)
        lib.profile.argtypes = lib.cost.argtypes = [ptr, ptr, ptr]
        lib.profile.restype = lib.cost.restype = ctypes.c_uint32
        lib.xp.argtypes = [ctypes.c_uint32, ctypes.c_uint8]
        lib.xp.restype = ctypes.c_uint32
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
            for slot, cur, prof in ((0, 0xd0, 0xf6), (1, 0xd4, 0xfa),
                                     (4, 0xe0, 0x106), (5, 0xe4, 0x10a)):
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
        print(f"{profiles} movement profiles and 10000 energy/XP cases matched")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

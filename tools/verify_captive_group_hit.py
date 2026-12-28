#!/usr/bin/env python3
"""Compare ordinary group hit arithmetic with local CAPPO execution."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
    UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SI, UC_X86_REG_SP, UC_X86_REG_SS)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("fingerprint", type=Path)
    args = parser.parse_args()
    exe = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = unpack_lzexe(exe) if exe[28:32] == b"LZ91" else exe[struct.unpack_from("<H", exe, 8)[0] * 16:]
    rng = random.Random(0x8d92)
    cases = [(rng.choice((6, 8, 0, 255, rng.randrange(256))), rng.randrange(65536),
              rng.randrange(65536), rng.randrange(2**32), rng.randrange(256), rng.randrange(65536))
             for _ in range(1024)]
    cases += [(6, hp, seed, 0, resistance, strength)
              for hp in (0, 1, 255, 65535) for seed in (0, 65535)
              for resistance in (0, 255) for strength in (0, 1, 65535)]
    # Exact subtraction reaches zero without taking CAPPO's signed-borrow
    # death branch. Exercise this boundary with varied resistance and seeds.
    for _ in range(256):
        seed, strength, resistance = rng.randrange(65536), rng.randrange(1, 65536), rng.randrange(256)
        rolled = (((seed * 0x5e5 + 0x29) & 65535) * strength) >> 16
        if rolled > (strength >> 3):
            damage = rolled - ((resistance * rolled) >> 8)
            cases.append((6, damage, seed, 0, resistance, strength))
    cases = [(*c, 0, 0) for c in cases]
    for _ in range(512):
        cases.append((rng.choice((6, 8, 0, 255)), rng.randrange(65536),
                      rng.randrange(65536), rng.randrange(2**32), rng.randrange(256),
                      rng.randrange(65536), rng.randrange(2), rng.randrange(2)))
    payload = "".join(" ".join(map(str, c)) + "\n" for c in cases)
    output = subprocess.run([str(args.fingerprint), "--group-hit-mode"], input=payload,
                            text=True, capture_output=True, check=True).stdout.splitlines()
    assert len(output) == len(cases)
    uc = Uc(UC_ARCH_X86, UC_MODE_16)
    uc.mem_map(0, 0x100000)
    uc.mem_write(0, image)
    base = 0xe3f * 16
    outcome = [0]
    def trace(machine, address, _size, _context):
        if address == 0x8dd4:
            outcome[0] = 1
        elif address == 0x8e21:
            outcome[0] = 2
            machine.emu_stop()
    uc.hook_add(UC_HOOK_CODE, trace)
    for case, line in zip(cases, output):
        state, hp, seed, total, resistance, strength = case[:6]
        forced_damage, forced_hit = case[6:]
        def put(offset, data):
            uc.mem_write(base + offset, data)
        put(0xb002, struct.pack("<H", 0xb100))
        put(0xb0fa, struct.pack("<H", 16))
        put(0xb100, struct.pack("<BBHBB", state, 0, hp, resistance, 0))
        put(0x5e91, struct.pack("<H", seed))
        put(0x8db3, struct.pack("<I", total))
        put(0x92ad, bytes([forced_damage]))
        put(0x9313, b"\0")
        put(0x9315, bytes([forced_hit]))
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_SS, 0x7000), (UC_X86_REG_SP, 0xfffc),
                           (UC_X86_REG_BX, 0xb000), (UC_X86_REG_SI, 0xb100),
                           (UC_X86_REG_CX, strength), (UC_X86_REG_AX, 0)):
            uc.reg_write(reg, value)
        uc.mem_write(0x7fffc, b"\x00\x01")
        outcome[0] = 0
        uc.emu_start(0x8d92, 0x100, count=200)
        actual = (outcome[0], uc.mem_read(base + 0xb100, 1)[0],
                  struct.unpack("<H", uc.mem_read(base + 0xb102, 2))[0],
                  struct.unpack("<H", uc.mem_read(base + 0x5e91, 2))[0],
                  struct.unpack("<I", uc.mem_read(base + 0x8db3, 4))[0])
        expected = tuple(map(int, line.split()))
        if actual != expected:
            raise SystemExit(f"Group hit mismatch for {case}: CAPPO {actual}, native {expected}")
    print(f"CAPPO ordinary group hit calculations verified: {len(cases)}")


if __name__ == "__main__":
    main()

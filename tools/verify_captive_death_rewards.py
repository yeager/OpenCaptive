#!/usr/bin/env python3
"""Compare the CAPPO 8E21 reward prelude against local executable execution."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_SI)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("fingerprint", type=Path)
    args = parser.parse_args()
    exe = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = unpack_lzexe(exe) if exe[28:32] == b"LZ91" else exe[struct.unpack_from("<H", exe, 8)[0] * 16:]
    rng = random.Random(0x8e21)
    cases = []
    for _ in range(512):
        state = rng.choice((0x1f, 0, 6, 255))
        flags, value = rng.randrange(256), rng.randrange(256)
        depth = rng.choice((0, 99, 100, 101, 65535, rng.randrange(65536)))
        kills, result = rng.choice((0xffffffff, rng.randrange(2**32))), rng.randrange(65536)
        party = [(rng.randrange(2**32), rng.choice((0, 0, 1, 65535)), rng.randrange(256))
                 for _ in range(4)]
        cases.append((state, flags, value, depth, kills, result, party))
    payload = "".join(" ".join(map(str, (*c[:6], *(v for slot in c[6] for v in slot)))) + "\n"
                      for c in cases)
    lines = subprocess.run([str(args.fingerprint), "--death-rewards"], input=payload,
                           text=True, capture_output=True, check=True).stdout.splitlines()
    assert len(lines) == len(cases)
    uc = Uc(UC_ARCH_X86, UC_MODE_16)
    uc.mem_map(0, 0x100000)
    uc.mem_write(0, image)
    base = 0xe3f * 16

    def put(offset, fmt, *values):
        uc.mem_write(base + offset, struct.pack(fmt, *values))

    def get(offset, fmt):
        return struct.unpack(fmt, uc.mem_read(base + offset, struct.calcsize(fmt)))[0]

    for case, line in zip(cases, lines):
        state, flags, value, depth, kills, result, party = case
        put(0xb100, "<B", state)
        put(0xb0fd, "<B", flags)
        put(0xb105, "<B", value)
        put(0x8d79, "<H", depth)
        put(0x9316, "<I", kills)
        put(0x92f6, "<H", result)
        for i, (xp, inactive, wisdom) in enumerate(party):
            at = 0x8dc7 + i * 0x10e
            put(at + 0x0b, "<B", wisdom)
            put(at + 0x22, "<I", xp)
            put(at + 0x32, "<H", inactive)
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_SS, 0x7000), (UC_X86_REG_SP, 0xfffc),
                           (UC_X86_REG_SI, 0xb100)):
            uc.reg_write(reg, value)
        uc.emu_start(0x8e21, 0x8e8a, count=500)
        actual = (get(0x9316, "<I"), get(0x92f6, "<H"),
                  *(get(0x8dc7 + i * 0x10e + 0x22, "<I") for i in range(4)))
        expected = tuple(map(int, line.split()))
        if actual != expected:
            raise SystemExit(f"Death reward mismatch: {case}: CAPPO {actual}, native {expected}")
    print(f"CAPPO death reward preludes verified: {len(cases)}")


if __name__ == "__main__":
    main()

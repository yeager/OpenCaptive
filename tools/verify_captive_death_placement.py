#!/usr/bin/env python3
"""Verify the CAPPO 8F9B placement-writer arguments using local execution."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
    UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_BX,
    UC_X86_REG_DX, UC_X86_REG_BP, UC_X86_REG_CX)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("fingerprint", type=Path)
    args = parser.parse_args()
    exe = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = unpack_lzexe(exe) if exe[28:32] == b"LZ91" else exe[struct.unpack_from("<H", exe, 8)[0] * 16:]
    rng = random.Random(0x8f9b)
    cases = [(state, rng.randrange(256), rng.randrange(256)) for state in range(256)]
    payload = struct.pack("<I", len(image)) + image + "".join(
        f"{state} {selector} {source}\n" for state, selector, source in cases).encode()
    lines = subprocess.run([str(args.fingerprint), "--death-placement"], input=payload,
                           capture_output=True, check=True).stdout.splitlines()
    assert len(lines) == len(cases)
    uc = Uc(UC_ARCH_X86, UC_MODE_16)
    uc.mem_map(0, 0x100000)
    uc.mem_write(0, image)
    base = 0xe3f * 16
    for (state, selector, source), line in zip(cases, lines):
        uc.mem_write(base + 0xb100, bytes((state, selector)))
        uc.mem_write(base + 0xa163, bytes((source,)))
        uc.mem_write(base + 0xb200, b"\x14\x0c")
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_SS, 0x7000), (UC_X86_REG_SP, 0xfffc),
                           (UC_X86_REG_SI, 0xb100), (UC_X86_REG_DI, 0xb200)):
            uc.reg_write(reg, value)
        uc.emu_start(0x8f9b, 0x4fd1, count=100)
        fields = uc.mem_read(base + 0xa163, 3)
        actual = (*fields, uc.reg_read(UC_X86_REG_BX) & 255,
                  uc.reg_read(UC_X86_REG_BP))
        expected = tuple(map(int, line.split()))
        if actual != expected or uc.reg_read(UC_X86_REG_CX) != 0x0c14 or uc.reg_read(UC_X86_REG_DX) & 255:
            raise SystemExit(f"Death placement mismatch for {state}: CAPPO {actual}, native {expected}")
    print(f"CAPPO death placement arguments verified: {len(cases)}")


if __name__ == "__main__":
    main()

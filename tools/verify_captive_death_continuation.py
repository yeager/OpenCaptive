#!/usr/bin/env python3
"""Compare CAPPO death redraw decisions against local execution."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
    UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_DX, UC_X86_REG_AX,
    UC_X86_REG_IP)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("fingerprint", type=Path)
    args = parser.parse_args()
    exe = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = unpack_lzexe(exe) if exe[28:32] == b"LZ91" else exe[struct.unpack_from("<H", exe, 8)[0] * 16:]
    rng = random.Random(0x8e9e)
    cases = [(rng.choice((16, 24, 32, 40, 128)), rng.randrange(256),
              rng.randrange(256), rng.choice((0, 15, 100, 65528, 65535, rng.randrange(65536))),
              rng.randrange(65536), rng.choice((0, 0x10b8, 0x10b9, rng.randrange(65536))))
             for _ in range(768)]
    table = bytes(rng.randrange(256) for _ in range(64))
    payload = table + "".join(
        " ".join(map(str, c)) + "\n" for c in cases).encode()
    lines = subprocess.run([str(args.fingerprint), "--death-continuation"], input=payload,
                           capture_output=True, check=True).stdout.splitlines()
    assert len(lines) == len(cases)
    uc = Uc(UC_ARCH_X86, UC_MODE_16)
    uc.mem_map(0, 0x100000)
    uc.mem_write(0, image)
    base = 0xe3f * 16
    uc.mem_write(base + 0x6a0b, table)
    redraw = []

    def trace(machine, address, _size, _context):
        if address not in (0x8f03, 0xa029):
            return
        if address == 0x8f03:
            redraw.append((machine.reg_read(UC_X86_REG_DX), machine.reg_read(UC_X86_REG_AX) & 255))
        sp = machine.reg_read(UC_X86_REG_SP)
        ret = struct.unpack("<H", machine.mem_read(0x70000 + sp, 2))[0]
        machine.reg_write(UC_X86_REG_SP, (sp + 2) & 65535)
        machine.reg_write(UC_X86_REG_IP, ret)

    uc.hook_add(UC_HOOK_CODE, trace)
    for case, line in zip(cases, lines):
        length, flags, value, depth, effect, selector = case
        uc.mem_write(base + 0xb202, struct.pack("<HB", length, flags))
        uc.mem_write(base + 0x8d79, struct.pack("<H", depth))
        uc.mem_write(base + 0x5e91, struct.pack("<H", effect))
        uc.mem_write(base + 0x8d8b, struct.pack("<H", selector))
        dx = value + 3 + min(depth, 100)
        for reg, val in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                         (UC_X86_REG_SS, 0x7000), (UC_X86_REG_SP, 0xfffc),
                         (UC_X86_REG_SI, 0xb100), (UC_X86_REG_DI, 0xb200),
                         (UC_X86_REG_DX, dx), (UC_X86_REG_AX, 0)):
            uc.reg_write(reg, val)
        redraw.clear()
        uc.emu_start(0x8e9e, 0x8f27, count=200)
        actual = (int(length == 16), int(length != 16 and selector <= 0x10b8),
                  len(redraw), *(v for pair in redraw for v in pair))
        expected = tuple(map(int, line.split()))
        if actual != expected:
            raise SystemExit(f"Death continuation mismatch {case}: CAPPO {actual}, native {expected}")
    print(f"CAPPO death continuations verified: {len(cases)}")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Compare native route lookup with local CAPPO instructions using Unicorn."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BP, UC_X86_REG_DX, UC_X86_REG_CX,
                               UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_IP)
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("test_holamap", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(args.cappo.read_bytes())
    if image[0xda31:0xda36] != bytes.fromhex("8bc2e82200"):
        raise ValueError("unexpected CAPPO lookup routine")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    def call(entry, registers):
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        for reg, value in registers:
            cpu.reg_write(reg, value & 0xffff)
        cpu.emu_start(0x10000 + entry, 0x17000, count=2000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("CAPPO lookup did not return")
        return cpu.reg_read(UC_X86_REG_AX)

    def world_pair(x, y, scale):
        call(0xd50b, [(UC_X86_REG_DX, x), (UC_X86_REG_BP, y),
                      (UC_X86_REG_CX, scale)])
        words = [cpu.reg_read(reg) for reg in (UC_X86_REG_DX, UC_X86_REG_BP)]
        signed = [word if word < 0x8000 else word - 0x10000 for word in words]
        return [max(-0x2800, min(0x2800, word)) for word in signed]

    rng = random.Random(0xda31)
    cases, expected = [], []
    for scale in range(9):
        for trial in range(400):
            if trial % 8 == 0:
                x, y = rng.randrange(65536), rng.randrange(65536)
            else:
                radius = min(0x2800 >> scale, 32000)
                x = (72 + rng.randint(-radius, radius)) & 0xffff
                y = (56 + rng.randint(-radius, radius)) & 0xffff
            wx, wy = world_pair(x, y, scale)
            px = call(0xda58, [(UC_X86_REG_AX, wx)])
            py = call(0xda58, [(UC_X86_REG_AX, wy)])
            if trial % 4 == 0:
                px ^= 1
            index = rng.randrange(151)
            table = bytearray(struct.pack("<HH", 32767, 32767) * 151)
            struct.pack_into("<HH", table, index * 4, px, py)
            cpu.mem_write(0x393f4, bytes(table))
            result = call(0xda31, [(UC_X86_REG_DX, wx), (UC_X86_REG_BP, wy)])
            expected.append(result if 1 <= result <= 150 else 0)
            signed = lambda n: n if n < 0x8000 else n - 0x10000
            cases.append(f"{scale} {x} {y} {index} {signed(px)} {signed(py)}\n")
    output = subprocess.check_output([str(args.test_holamap.resolve()), "--lookup"],
                                     input="".join(cases), text=True)
    actual = list(map(int, output.split()))
    if actual != expected:
        for i, (a, b) in enumerate(zip(actual, expected)):
            if a != b:
                raise ValueError(f"case {i}: native={a}, CAPPO={b}, input={cases[i].strip()}")
        raise ValueError("native result count mismatch")
    print(f"CAPPO route lookup matched {len(cases)} cases across all zoom levels")


if __name__ == "__main__":
    main()

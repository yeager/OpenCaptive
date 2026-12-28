#!/usr/bin/env python3
"""Compare the 8933h/29F3h no-matching-instance branch with local CAPPO."""

import argparse
from pathlib import Path
import random
import struct

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_DI,
                               UC_X86_REG_DS, UC_X86_REG_SP, UC_X86_REG_SS)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    exe = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = unpack_lzexe(exe) if exe[28:32] == b"LZ91" else exe[struct.unpack_from("<H", exe, 8)[0] * 16:]
    base = 0xe3f * 16
    data = image[base:]
    rng = random.Random(8933)
    checked = 0
    for selector in range(16):
        list_offset = struct.unpack_from("<H", data, 0x9c90 + selector * 2)[0]
        count = data[list_offset]
        count = count if count <= 128 else 0
        allowed = set(data[list_offset + 1:list_offset + 2 + count])
        absent = [i for i in range(16) if i not in allowed]
        if not absent:
            continue
        for _ in range(16):
            uc = Uc(UC_ARCH_X86, UC_MODE_16)
            uc.mem_map(0, 0x100000)
            uc.mem_write(0, image)
            def put(offset, value):
                uc.mem_write(base + offset, value)
            def word(offset):
                return struct.unpack("<H", uc.mem_read(base + offset, 2))[0]
            position = rng.randrange(32) * 256 + rng.randrange(64)
            player = position ^ 0x0100
            flags = rng.randrange(256)
            dispatch = rng.randrange(256)
            header = bytes([position & 255, position >> 8, 16, 0,
                            rng.randrange(256), flags, 0, 0])
            instance = bytes([0, rng.choice(absent), 0, 0, 0, 0, 0, 0])
            put(0x6a4f, header + instance + bytes.fromhex("82888188"))
            put(0x5e80, bytes([player & 255]))
            put(0x5e82, bytes([player >> 8]))
            put(0x5d13, bytes([dispatch]))
            put(0xb000, struct.pack("<HBBBBBB", position, 0, 0, 0, selector, 0, 0))
            uc.reg_write(UC_X86_REG_CS, 0)
            uc.reg_write(UC_X86_REG_DS, 0xe3f)
            uc.reg_write(UC_X86_REG_DI, 0xb000)
            uc.reg_write(UC_X86_REG_SS, 0x7000)
            uc.reg_write(UC_X86_REG_SP, 0xfffc)
            uc.mem_write(0x7fffc, b"\x00\x01")
            uc.emu_start(0x8933, 0x100, count=2000)
            assert uc.reg_read(UC_X86_REG_AX) == 0xffff
            assert uc.mem_read(base + 0x6a54, 1)[0] == flags | 0x14
            assert uc.mem_read(base + 0x5d13, 1)[0] == dispatch | 0x80
            assert word(0x5eee) == (header[4] | header[5] << 8)
            checked += 1
    if not checked:
        raise SystemExit("No applicable selector lists")
    print(f"CAPPO empty-group effects verified: {checked}")


if __name__ == "__main__":
    main()

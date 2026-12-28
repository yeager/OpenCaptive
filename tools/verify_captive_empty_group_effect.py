#!/usr/bin/env python3
"""Compare the 8933h/29F3h no-matching-instance branch with local CAPPO."""

import argparse
from pathlib import Path
import random
import struct

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_CX, UC_X86_REG_DI,
                               UC_X86_REG_DS, UC_X86_REG_IP, UC_X86_REG_SP,
                               UC_X86_REG_SS)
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
    # 98BA temporarily uses the caller's CH, then restores the source
    # template used by 9881/6EFF. Skip the unrelated writer at its entry.
    for y in range(32):
        uc = Uc(UC_ARCH_X86, UC_MODE_16)
        uc.mem_map(0, 0x100000)
        uc.mem_write(0, image)
        uc.mem_write(base + 0x5e80, bytes([20]))
        uc.mem_write(base + 0x5e82, bytes([y]))
        uc.reg_write(UC_X86_REG_CS, 0)
        uc.reg_write(UC_X86_REG_CX, y << 8)
        uc.reg_write(UC_X86_REG_DS, 0xe3f)
        uc.reg_write(UC_X86_REG_SS, 0x7000)
        uc.reg_write(UC_X86_REG_SP, 0xfffc)
        uc.mem_write(0x7fffc, b"\x00\x01")
        observed = []
        def skip_writer(machine, address, _size, _context):
            if address != 0x6eff:
                return
            observed.append(machine.mem_read(base + 0x9c79, 1)[0])
            sp = machine.reg_read(UC_X86_REG_SP)
            ret = struct.unpack("<H", machine.mem_read(0x70000 + sp, 2))[0]
            machine.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            machine.reg_write(UC_X86_REG_IP, ret)
        uc.hook_add(UC_HOOK_CODE, skip_writer)
        uc.emu_start(0x98ba, 0x100, count=2000)
        assert observed == [y]
        assert uc.mem_read(base + 0x9c79, 1)[0] == 4
    assert data[0x9c79] == 4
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
    # Exercise 8A57 with matching instances whose 8D92 checks all return
    # before changing the instances. Compare both RNG streams and flags.
    selector = 4
    offset = struct.unpack_from("<H", data, 0x9c90 + 2 * selector)[0]
    count = data[offset]
    allowed = set(data[offset + 1:offset + 2 + (count if count <= 128 else 0)])
    candidates = sorted(allowed & set(range(16)))
    if not candidates:
        raise SystemExit("No matching selector candidates")
    checked = 0
    for _ in range(5000):
        n = rng.randrange(1, 4)
        depth, high = rng.randrange(16), rng.randrange(256)
        strength = ((depth * 16 + 14) * (0x81 | high)) // n | 1
        selector_rng, effect_rng = rng.randrange(65536), rng.randrange(65536)
        original_selector, original_effect = selector_rng, effect_rng
        flags = rng.randrange(256)
        original_flags = flags
        flags |= 0x14
        product = selector_rng * 0x5e5
        dx = product >> 16
        selector_rng = (product + 0x29) & 65535
        if selector_rng <= 0x58f0 and flags & 0x10:
            flags |= 8
        safe = True
        for _ in range(n):
            dx = (dx & 0xff00) | ((dx + 1) & 255)
            if dx & 0x80:
                continue
            effect_rng = (effect_rng * 0x5e5 + 0x29) & 65535
            if effect_rng * strength >> 16 > strength >> 3:
                safe = False
            dx = strength >> 3
        if not safe:
            continue
        uc = Uc(UC_ARCH_X86, UC_MODE_16)
        uc.mem_map(0, 0x100000)
        uc.mem_write(0, image)
        position = 0x0c14
        header = bytes([20, 12, 8 + n * 8, 0, 0, original_flags, 0, 0])
        instances = b"".join(bytes([0, rng.choice(candidates), 255, 255, 0, 0, 0, 0])
                             for _ in range(n))
        uc.mem_write(base + 0x6a4f, header + instances + bytes.fromhex("82888188"))
        uc.mem_write(base + 0x5e80, bytes([1]))
        uc.mem_write(base + 0x5e82, bytes([1]))
        uc.mem_write(base + 0x9306, b"\x00\x00")
        uc.mem_write(base + 0x92ad, b"\x00")
        uc.mem_write(base + 0x8d8b, struct.pack("<H", original_selector))
        uc.mem_write(base + 0x5e91, struct.pack("<H", original_effect))
        uc.mem_write(base + 0xb000, struct.pack("<HBBBBBB", position, 0, 0, 0,
                                                selector, depth * 16 + 14, 0x81 | high))
        uc.reg_write(UC_X86_REG_CS, 0)
        uc.reg_write(UC_X86_REG_DS, 0xe3f)
        uc.reg_write(UC_X86_REG_DI, 0xb000)
        uc.reg_write(UC_X86_REG_SS, 0x7000)
        uc.reg_write(UC_X86_REG_SP, 0xfffc)
        uc.mem_write(0x7fffc, b"\x00\x01")
        uc.emu_start(0x8933, 0x100, count=10000)
        assert uc.reg_read(UC_X86_REG_AX) == 0
        assert uc.mem_read(base + 0x6a54, 1)[0] == flags
        assert uc.mem_read(base + 0x6a57, n * 8) == instances
        assert struct.unpack("<H", uc.mem_read(base + 0x8d8b, 2))[0] == selector_rng
        assert struct.unpack("<H", uc.mem_read(base + 0x5e91, 2))[0] == effect_rng
        checked += 1
        if checked == 128:
            break
    if checked < 128:
        raise SystemExit(f"Only {checked} no-damage cases")
    print(f"CAPPO matching no-damage effects verified: {checked}")


if __name__ == "__main__":
    main()

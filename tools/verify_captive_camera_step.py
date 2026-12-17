#!/usr/bin/env python3
"""Compare camera step selection with local CAPPO instructions using Unicorn."""
import argparse
import ctypes as c
from pathlib import Path
import random
import struct

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP)

    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x98e3:0x98e8] != bytes.fromhex("c6069b92ff"):
        raise ValueError("Unexpected CAPPO camera routine")
    table = 0xe3f * 16 + 0x9c7c
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, image[:0x10000])
    cpu.mem_write(0x30000 + 0x9c7c, image[table:table + 12])
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    cpu.reg_write(UC_X86_REG_SS, 0x5000)
    cpu.reg_write(UC_X86_REG_SP, 0xff00)
    reached = []

    def stop(uc, address, size, _):
        if address == 0x19935:
            reached.append(int.from_bytes(uc.mem_read(0x35e95, 2), "little"))
            uc.emu_stop()
        elif address == 0x1994d:
            reached.append(None)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop)
    step = c.CDLL(str(args.native_library.resolve())).captive_navigation_camera_step
    step.argtypes = [c.c_uint16, c.c_uint16, c.POINTER(c.c_uint16)]
    step.restype = c.c_bool
    rng = random.Random(0x98e3)
    cases = [(p, t) for p in (0, 1, 0xff, 0xff00, 0xffff, 0x0a0b)
             for t in (0, 1, 0xff, 0xff00, 0xffff, 0x0a0b)]
    cases += [(rng.randrange(65536), rng.randrange(65536)) for _ in range(5000)]
    cases += [(0x0a0b, ((10 + dy) & 255) * 256 + ((11 + dx) & 255))
              for dx in range(-4, 5) for dy in range(-4, 5)]
    for player, target in cases:
        cpu.reg_write(UC_X86_REG_SP, 0xff00)
        cpu.mem_write(0x35e80, struct.pack("<H", player & 255))
        cpu.mem_write(0x35e82, struct.pack("<H", player >> 8))
        cpu.mem_write(0x35e95, struct.pack("<H", target))
        reached.clear()
        cpu.emu_start(0x198e3, 0x20000, count=100)
        camera = c.c_uint16()
        result = step(player, target, c.byref(camera))
        if not reached or result != (reached[0] is not None) or (result and camera.value != reached[0]):
            raise AssertionError((hex(player), hex(target), reached, result, hex(camera.value)))
    print(f"CAPPO camera selection matched for {len(cases)} cases")


if __name__ == "__main__":
    main()

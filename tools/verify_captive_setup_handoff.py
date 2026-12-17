#!/usr/bin/env python3
"""Compare the phase-1 arrival handoff with local CAPPO instructions."""
import argparse
import ctypes as c
from pathlib import Path
import random
import struct

from verify_captive_gm_map import unpack_lzexe


class Handoff(c.Structure):
    _fields_ = [(name, c.c_uint16) for name in ("ax", "bx", "cx", "dx")]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_IP)

    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x4520:0x4524] != bytes.fromhex("833efd8c") or \
       image[0xca36:0xca39] != bytes.fromhex("e88343"):
        raise ValueError("unexpected CAPPO setup code")
    handoff = c.CDLL(str(args.native_library.resolve())).captive_navigation_setup_handoff
    handoff.argtypes = [c.c_uint16] * 7 + [c.POINTER(Handoff), c.POINTER(Handoff)]
    handoff.restype = c.c_bool
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    reached = []

    def stop(uc, address, size, _):
        reached.append(address == 0x14546)
        uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop, begin=0x14546, end=0x14549)

    def word(offset, value):
        cpu.mem_write(0x30000 + offset, struct.pack("<H", value))

    rng = random.Random(0x452054fd)
    for i in range(1000):
        phase = rng.choice((1, 1, 1, 2, 3))
        ret = rng.choice((0, 1, 4))
        x, y = rng.randrange(64), rng.randrange(32)
        tx, ty = (x, y) if i % 2 else (rng.randrange(64), rng.randrange(32))
        point = rng.randrange(1, 151)
        current = Handoff(*(rng.randrange(65536) for _ in range(2)), 2,
                          rng.randrange(65536))
        for offset, value in ((0x8cfd, phase), (0x931e, ret), (0x5e80, x),
                              (0x5e82, y), (0x8cf5, tx), (0x8cf7, ty),
                              (0x92e4, point), (0x5e86, current.ax),
                              (0x92ec, current.bx), (0x92e0, current.dx)):
            word(offset, value)
        reached.clear()
        cpu.emu_start(0x14520, 0x1454a, count=30)
        result = Handoff()
        accepted = handoff(phase, ret, x, y, tx, ty, point, c.byref(current), c.byref(result))
        if reached != [accepted]:
            raise AssertionError(("arrival", i, reached, accepted))
        if accepted:
            # Setup's preceding calls leave the four handoff inputs intact.
            # Start at selector selection and stop before the external EXEC.
            cpu.emu_start(0x1c9f2, 0x1ca36, count=40)
            if cpu.reg_read(UC_X86_REG_IP) != 0xca36:
                raise AssertionError("GM boundary not reached")
            actual = tuple(cpu.reg_read(reg) for reg in
                           (UC_X86_REG_AX, UC_X86_REG_CX, UC_X86_REG_BX, UC_X86_REG_DX))
            if actual != tuple(getattr(result, name) for name, _ in Handoff._fields_):
                raise AssertionError(("handoff", i, actual))
    print("CAPPO setup handoff cases=1000, differences=0")


if __name__ == "__main__":
    main()

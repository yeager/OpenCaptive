#!/usr/bin/env python3
"""Compare the native setup-arrival gate with local CAPPO instructions."""
import argparse
import ctypes as c
from pathlib import Path
import random

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import UC_X86_REG_CS, UC_X86_REG_DS
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x4520:0x4524] != bytes.fromhex("833efd8c"):
        raise ValueError("unexpected CAPPO arrival gate")
    arrived = c.CDLL(str(args.native_library.resolve())).captive_navigation_arrived
    arrived.argtypes = [c.c_uint16] * 6
    arrived.restype = c.c_bool
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    reached = []

    def stop(uc, address, size, _):
        if address in (0x14546, 0x14549):
            reached.append(address == 0x14546)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop)
    rng = random.Random(4520)
    outcomes = set()
    for i in range(1000):
        phase = rng.choice((1, 1, 2, 3, 0))
        ret = rng.choice((0, 1, 3, 4))
        x, y = rng.randrange(64), rng.randrange(32)
        tx, ty = (x, y) if i % 2 else (rng.randrange(64), rng.randrange(32))
        for offset, value in ((0x8CFD, phase), (0x931E, ret),
                              (0x5E80, x), (0x5E82, y),
                              (0x8CF5, tx), (0x8CF7, ty)):
            cpu.mem_write(0x30000 + offset, value.to_bytes(2, "little"))
        reached.clear()
        cpu.emu_start(0x14520, 0x1454A, count=30)
        expected = arrived(phase, ret, x, y, tx, ty)
        assert reached == [expected], (phase, ret, x, y, tx, ty, reached)
        actual_phase = int.from_bytes(cpu.mem_read(0x38CFD, 2), "little")
        assert actual_phase == (3 if expected else phase)
        outcomes.add(expected)
    assert outcomes == {False, True}
    print("CAPPO arrival cases=1000, differences=0")


if __name__ == "__main__":
    main()

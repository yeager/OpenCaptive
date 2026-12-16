#!/usr/bin/env python3
"""Compare CAPPO's reentry continuation with the native model using local data."""
import argparse
import ctypes as c
from pathlib import Path
import random

from verify_captive_gm_map import unpack_lzexe


class State(c.Structure):
    _fields_ = [(name, c.c_uint16) for name in
                ("phase", "return_phase", "countdown", "player_x", "player_y")]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_IP)
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x6500:0x6506] != bytes.fromhex("c706fd8c0100"):
        raise ValueError("unexpected CAPPO reentry")
    finish = c.CDLL(str(args.native_library.resolve())).captive_navigation_finish_reentry
    finish.argtypes = [c.POINTER(State), c.c_uint16, c.c_uint16]
    finish.restype = None
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    rng = random.Random(6500)
    offsets = (0x8CFD, 0x931E, 0x931C, 0x5E80, 0x5E82)
    for _ in range(1000):
        state = State(*(rng.randrange(65536) for _ in offsets))
        setup_x, setup_y = rng.randrange(65536), rng.randrange(65536)
        for offset, (name, _) in zip(offsets, State._fields_):
            cpu.mem_write(0x30000 + offset, getattr(state, name).to_bytes(2, "little"))
        cpu.reg_write(UC_X86_REG_SP, 0xFFFE)
        # Stop at the external setup call and supply its output.
        cpu.emu_start(0x16500, 0x154FD, count=20)
        if cpu.reg_read(UC_X86_REG_IP) != 0x54FD:
            raise ValueError("setup boundary not reached")
        sp = cpu.reg_read(UC_X86_REG_SP)
        ret = int.from_bytes(cpu.mem_read(0x90000 + sp, 2), "little")
        if ret != 0x650A:
            raise ValueError("unexpected setup return")
        cpu.mem_write(0x38CF5, setup_x.to_bytes(2, "little"))
        cpu.mem_write(0x38CF7, setup_y.to_bytes(2, "little"))
        cpu.reg_write(UC_X86_REG_SP, (sp + 2) & 0xFFFF)
        cpu.emu_start(0x1650A, 0x16523, count=30)
        if cpu.reg_read(UC_X86_REG_IP) != 0x6523:
            raise ValueError("reentry did not finish")
        finish(c.byref(state), setup_x, setup_y)
        for offset, (name, _) in zip(offsets, State._fields_):
            actual = int.from_bytes(cpu.mem_read(0x30000 + offset, 2), "little")
            if actual != getattr(state, name):
                raise AssertionError((name, actual, getattr(state, name)))
    print("CAPPO reentry cases=1000, differences=0")


if __name__ == "__main__":
    main()

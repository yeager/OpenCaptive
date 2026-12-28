#!/usr/bin/env python3
"""Compare the native 69AD passage probe with CAPPO's live 6284 classifier."""
import argparse
from pathlib import Path
import random
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
        UC_X86_REG_SP, UC_X86_REG_CX, UC_X86_REG_BX, UC_X86_REG_DX, UC_X86_REG_AX,
        UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_IP, UC_X86_REG_EFLAGS)
    image = bytearray(unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE")))
    if image[0x233f:0x2342] != bytes.fromhex("b83f0e"):
        raise ValueError("Unexpected CAPPO record segment load")
    image[0x2340:0x2342] = bytes.fromhex("0030")
    if image[0x69ad] != 0x56 or image[0x69b1:0x69b3] != bytes.fromhex("5e80"):
        raise ValueError("Unexpected CAPPO probe entry")
    rng = random.Random(0x69ad)
    cases = [(source, target, direction, mode, matched, state)
             for target in range(256) for direction in range(4) for mode in (0, 3)
             for source, matched, state in ((rng.randrange(256), 0, 0),
                                             (rng.randrange(256), 1, rng.randrange(5)),
                                             (0x38, 0, 0), (0x39, 0, 0), (0x3a, 0, 0))]
    payload = "".join(" ".join(map(str, case)) + "\n" for case in cases)
    native = subprocess.check_output([str(args.helper.resolve()), "--passage-probe"],
                                     input=payload, text=True).splitlines()
    if len(native) != len(cases):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, bytes(image))
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    dx, dy = (0, -1, 0, 1), (-1, 0, 1, 0)
    for case, expected in zip(cases, native):
        source, target, direction, mode, matched, state = case
        x, y = 32 + dx[direction], 16 + dy[direction]
        pos = (y << 8) | x
        cpu.mem_write(0x37cb3 + 16 * 64 + 32, bytes([source]))
        cpu.mem_write(0x37cb3 + y * 64 + x, bytes([target]))
        cpu.mem_write(0x35e84, bytes([direction]))
        cpu.mem_write(0x38cfd, mode.to_bytes(2, "little"))
        for bank in (0x5ea3, 0x5eb3):
            for i in range(4):
                record = pos.to_bytes(2, "little") + bytes([state, 0]) if matched and i == 0 else b"\xff" * 4
                cpu.mem_write(0x30000 + bank - 4 * i, record)
        cpu.mem_write(0x9fffc, b"\x00\x70")
        for reg, value in ((UC_X86_REG_SP, 0xfffc), (UC_X86_REG_CX, 32),
                           (UC_X86_REG_BX, 0xff10), (UC_X86_REG_DX, direction),
                           (UC_X86_REG_AX, 0), (UC_X86_REG_SI, 0), (UC_X86_REG_DI, 0),
                           (UC_X86_REG_EFLAGS, 2)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x169ad, 0x17000, count=3000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("CAPPO probe did not return")
        actual = int(bool(cpu.reg_read(UC_X86_REG_EFLAGS) & 0x40))
        if actual != int(expected):
            raise ValueError(f"Probe mismatch {case}: native={expected}, CAPPO={actual}")
    print(f"Passage probes compared={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

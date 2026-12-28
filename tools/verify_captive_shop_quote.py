#!/usr/bin/env python3
"""Compare native shop quotes with the locally supplied CAPPO routine."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                    UC_X86_REG_SP, UC_X86_REG_DX, UC_X86_REG_IP,
                                    UC_X86_REG_AX, UC_X86_REG_SI, UC_X86_REG_BX,
                                    UC_X86_REG_CX, UC_X86_REG_DI)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0xb1ef:0xb1f2] != bytes.fromhex("505351"):
        raise ValueError("Unexpected CAPPO price routine")
    rng = random.Random(0xb1ef)
    cases = [(rng.choice((0, 1, 0xffff, rng.randrange(65536))),
              rng.randrange(65536), rng.randrange(65536), rng.randrange(65536),
              rng.randrange(65536), rng.randrange(65536)) for _ in range(5000)]
    payload = "".join(" ".join(map(str, case)) + "\n" for case in cases)
    lines = subprocess.check_output([str(args.helper.resolve()), "--quote"],
                                    input=payload, text=True).splitlines()
    if len(lines) != len(cases):
        raise ValueError("Unexpected quote count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    for case, line in zip(cases, lines):
        base, increment, flags, mission, selection, variant = case
        cpu.mem_write(0x39e60, struct.pack("<4H", 0, base, increment, flags))
        for offset, value in ((0xae6c, 0x9e60), (0x8d11, 0), (0x5e86, mission),
                              (0x8d13, selection), (0x8d15, variant)):
            cpu.mem_write(0x30000 + offset, struct.pack("<H", value))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x1b1ef, 0x17000, count=100)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000 or cpu.reg_read(UC_X86_REG_DX) != int(line):
            raise ValueError(f"Quote mismatch for {case}")
    availability = [(kind << 8, mission, shop) for kind in range(256)
                    for mission in (0, 1, 2, 9, 18, 99, 100, 65535)
                    for shop in range(1, 10)]
    lines = subprocess.check_output([str(args.helper.resolve()), "--available"],
        input="".join(f"{base} {mission} {shop}\n" for base, mission, shop in availability),
        text=True).splitlines()
    if len(lines) != len(availability):
        raise ValueError("Unexpected availability count")
    for (base, mission, shop), line in zip(availability, lines):
        cpu.mem_write(0x39e60, struct.pack("<4H", 0, base, 0, 0))
        cpu.mem_write(0x35e86, struct.pack("<H", mission))
        cpu.mem_write(0x38d03, struct.pack("<H", shop))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_SI, 0x9e60)
        cpu.emu_start(0x1b0d6, 0x17000, count=100)
        actual = bool(cpu.reg_read(UC_X86_REG_DX) & 255)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000 or actual != bool(int(line)):
            raise ValueError(f"Availability mismatch for {(base, mission, shop)}")
    labels = subprocess.check_output([str(args.helper.resolve()), "--labels"],
                                     input=image).decode("ascii").splitlines()
    if len(labels) != 0x2f8 // 8:
        raise ValueError("Unexpected label count")
    cpu.mem_write(0x30000, image[0xe3f0:0xe3f0 + 0x10000])
    for index, label in enumerate(labels):
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_AX, index)
        cpu.emu_start(0x1b414, 0x17000, count=200000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("Unexpected catalogue lookup return")
        pos = cpu.reg_read(UC_X86_REG_SI)
        if cpu.mem_read(0x30000 + pos, 1)[0] < 32:
            pos += 1
        raw = bytes(cpu.mem_read(0x30000 + pos, 128)).split(b"\0", 1)[0]
        expected = "".join(chr(c) for c in raw if 32 <= c <= 126)[:127]
        if label != expected:
            raise ValueError(f"Catalogue label mismatch at index {index}")
    components = subprocess.check_output([str(args.helper.resolve()), "--components"],
                                         input=image).decode("ascii").splitlines()
    if len(components) != 95 * 16:
        raise ValueError("Unexpected component count")
    n = 0
    for index in range(95):
        for selection in (0, 1, 7, 31):
            for variant in (0, 1, 7, 255):
                cpu.mem_write(0x38d0d, bytes(4))
                cpu.mem_write(0x3ae6c, struct.pack("<H", 0x9e60))
                cpu.mem_write(0x9fffc, b"\x00\x70")
                for reg, value in ((UC_X86_REG_SP, 0xfffc), (UC_X86_REG_AX, index + 1),
                                   (UC_X86_REG_CX, selection), (UC_X86_REG_BX, variant),
                                   (UC_X86_REG_DI, 0x8d0d)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x1acfc, 0x17000, count=100)
                actual = bytes(cpu.mem_read(0x38d0d, 4)).hex()
                if cpu.reg_read(UC_X86_REG_IP) != 0x7000 or actual != components[n]:
                    raise ValueError(f"Component mismatch at {(index, selection, variant)} "
                                     f"native={components[n]} original={actual}")
                n += 1
    print(f"Shop quotes={len(cases)}, availability={len(availability)}, labels={len(labels)}, "
          f"components={n}, differences=0")


if __name__ == "__main__":
    main()

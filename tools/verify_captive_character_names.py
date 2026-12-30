#!/usr/bin/env python3
"""Compare character initialization with the local CAPPO name routine."""
import argparse
from pathlib import Path
import random
import string
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_CX,
        UC_X86_REG_IP, UC_X86_REG_EFLAGS)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0xb60b:0xb610] != bytes.fromhex("8b0e54ae49"):
        raise ValueError("Unexpected CAPPO character initializer")
    rng = random.Random(0xb60b)
    alphabet = string.ascii_uppercase + string.digits + " =./"
    # B52C translates BIOS scan codes through these two parallel tables.
    base = 0xe3f0
    scans = image[base + 0xbec0:base + 0xbf00]
    count = scans.index(0xff)
    mapped = image[base + 0xbe8c:base + 0xbe8c + count]
    printable = {chr(c) for c in mapped if 32 <= c < 127}
    if printable != set(alphabet):
        raise ValueError("Unexpected CAPPO character input alphabet")
    names = list(alphabet) + ["".join(rng.choice(alphabet) for _ in range(n))
                               for n in range(1, 20) for _ in range(64)]
    native = subprocess.check_output([str(args.helper.resolve()), "--character-names"],
        input="".join(name + "\n" for name in names), text=True).splitlines()
    if len(native) != len(names):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_ES, 0x3000), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    for i, (name, line) in enumerate(zip(names, native)):
        index = i % 4 + 1
        record = 0x30000 + 0x91ff + (index - 1) * 0x22
        cpu.mem_write(record, bytes(0x22))
        cpu.mem_write(0x38000, name.encode("ascii") + b"\0")
        cpu.mem_write(0x9fffc, b"\x00\x70")
        for reg, value in ((UC_X86_REG_SP, 0xfffc), (UC_X86_REG_SI, 0x8000),
                           (UC_X86_REG_EFLAGS, 2)):
            cpu.reg_write(reg, value)
        cpu.mem_write(0x30000 + 0xae54, index.to_bytes(2, "little"))
        cpu.emu_start(0x1b60b, 0x17000, count=1000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("CAPPO initializer did not return")
        raw = bytes(cpu.mem_read(record, 0x22))
        expected = [*raw[9:12], raw[0], raw[1]]
        if raw[12:].split(b"\0", 1)[0] != name.encode("ascii") or \
                list(map(int, line.split())) != expected:
            raise AssertionError(f"Character initialization mismatch at case {i}")
    print(f"Character names compared={len(names)}, differences=0")


if __name__ == "__main__":
    main()

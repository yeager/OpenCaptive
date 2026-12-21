#!/usr/bin/env python3
"""Compare the 5Bh discovery handler with local CAPPO in memory."""
import argparse
from pathlib import Path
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
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x90fc:0x9101] != bytes.fromhex("803ec59201"):
        raise ValueError("unexpected discovery handler")
    table = image[0xe3f * 16 + 0x1456:0xe3f * 16 + 0x1456 + 32]
    if struct.unpack("<16H", table) != tuple(1 << i for i in range(16)):
        raise ValueError("unexpected discovery masks")
    # The native map supports eleven types. Once all are discovered it
    # deliberately declines to create a twelfth, non-map discovery.
    cases = [(mask, enabled) for mask in range(0x7ff) for enabled in (0, 1)]
    results = subprocess.check_output([str(args.helper.resolve()), "--discover"],
        input="".join(f"{mask} {enabled}\n" for mask, enabled in cases).encode()).splitlines()
    if len(results) != len(cases):
        raise ValueError("unexpected result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.mem_write(0x30000 + 0x1456, table)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    differences = 0
    for (mask, enabled), result in zip(cases, results):
        cpu.mem_write(0x392c5, bytes([enabled]))
        cpu.mem_write(0x392f2, struct.pack("<H", mask))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_SI, 0x9dc2)
        cpu.emu_start(0x190fc, 0x17000, count=500)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("discovery handler did not return")
        actual = struct.unpack("<H", cpu.mem_read(0x392f2, 2))[0]
        differences += tuple(map(int, result.split())) != (int(actual != mask), actual)
    print(f"Discovery cases={len(cases)}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

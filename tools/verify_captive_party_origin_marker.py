#!/usr/bin/env python3
"""Compare the vacated cell's marker after isolated player steps in CAPPO."""
import argparse
from pathlib import Path
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local CAPPO executable or DOS ZIP")
    parser.add_argument("helper", type=Path, help="Native captive_step_fingerprint")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
        UC_X86_REG_DX, UC_X86_REG_BP, UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)

    image = bytearray(unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE")))
    if image[0x7db5:0x7db8] != bytes.fromhex("e8cce4"):
        raise ValueError("Unexpected CAPPO player movement entry")
    image[0x2340:0x2342] = bytes.fromhex("0030")
    image[0x11] = 5  # Skip the unrelated sound path.
    native = [tuple(map(int, line.split())) for line in subprocess.check_output(
        [str(args.helper.resolve()), "--party-origin-markers"], text=True).splitlines()]
    if len(native) != 8 or any(len(row) != 4 for row in native):
        raise ValueError("Invalid native marker results")

    index = 0
    base = 0x30000
    for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
        for marker in (0, 1):
            cpu = Uc(UC_ARCH_X86, UC_MODE_16)
            cpu.mem_map(0, 0x200000)
            cpu.mem_write(0x10000, bytes(image))
            cpu.mem_write(base + 0x7cb3, bytes([0x20]) * 2048)
            origin = base + 0x7cb3 + 10 * 64 + 10
            cpu.mem_write(origin, bytes([0x20 | marker << 7]))
            cpu.mem_write(base + 0x5e80, bytes((10, 0, 10, 0)))
            cpu.mem_write(base + 0x8cfd, bytes((3, 0)))
            cpu.mem_write(base + 0x5e97, bytes([255]) * 80)
            cpu.mem_write(0x9fffa, bytes.fromhex("00000070"))
            for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xfffa),
                (UC_X86_REG_CX, 10), (UC_X86_REG_BX, 10), (UC_X86_REG_DX, direction),
                (UC_X86_REG_AX, 0), (UC_X86_REG_BP, 0)):
                cpu.reg_write(reg, value)
            cpu.emu_start(0x17db5, 0x17000, count=30000)
            if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                raise ValueError("CAPPO player step did not return")
            x = int.from_bytes(cpu.mem_read(base + 0x5e80, 2), "little")
            y = int.from_bytes(cpu.mem_read(base + 0x5e82, 2), "little")
            expected = (1, x, y, cpu.mem_read(origin, 1)[0] >> 7)
            if (x, y) != (10 + dx, 10 + dy) or native[index] != expected:
                raise ValueError(f"Origin marker mismatch at direction {direction}, marker {marker}")
            index += 1
    print(f"Vacated player cells compared={index}, differences=0")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

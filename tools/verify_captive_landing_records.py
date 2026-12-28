#!/usr/bin/env python3
"""Compare generated landing interaction records with local GM in memory."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gm", type=Path)
    parser.add_argument("helper", type=Path)
    parser.add_argument("--cappo", type=Path, help="verify landing and panel copy descriptors in local CAPPO")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP, UC_X86_REG_EFLAGS)

    gm = bytearray(unpack_lzexe(read_dos_executable(args.gm, "GM.EXE")))
    if args.cappo:
        cap = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
        destination, segment, size = struct.unpack_from("<3H", cap, 0x0E3F * 16 + 0x1204 + 2 * 6)
        if (destination, segment, size) != (0x600B, 0x0E3F, 18):
            raise ValueError("Unexpected CAPPO panel copy descriptor")
        destination, segment, size = struct.unpack_from("<3H", cap, 0x0E3F * 16 + 0x1204 + 3 * 6)
        if (destination, segment, size) != (0x601D, 0x0E3F, 8):
            raise ValueError("Unexpected CAPPO landing copy descriptor")
    if gm[0x25:0x28] != bytes.fromhex("b8cf02"):
        raise ValueError("Unexpected GM entry")
    gm[0x26:0x28] = struct.pack("<H", 0x12cf)
    gm[0xc6:0xc8] = struct.pack("<H", 0x12cf)
    count = 0
    for ax in (0, 1, 4):
        for bx in (0, 1, 15, 150):
            for cx in (0, 2, 6):
                for dx in (0, 7):
                    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                    cpu.mem_map(0, 0x200000)
                    cpu.mem_write(0x10000, bytes(gm))
                    cpu.mem_write(0x4f4, struct.pack("<4H", ax, bx, cx, dx))
                    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0),
                        (UC_X86_REG_ES, 0), (UC_X86_REG_SS, 0x9000),
                        (UC_X86_REG_SP, 0xfffe), (UC_X86_REG_EFLAGS, 2)):
                        cpu.reg_write(reg, value)
                    cpu.emu_start(0x10008, 0x100bc, count=20_000_000)
                    if cpu.reg_read(UC_X86_REG_IP) != 0xbc:
                        raise ValueError("GM did not reach the copy boundary")
                    landing_source = struct.unpack("<H", cpu.mem_read(0x12cf0 + 0x6df0 + 2 * 3, 2))[0]
                    if landing_source != 0x3df6:
                        raise ValueError("Unexpected GM landing source")
                    digest = hashlib.sha256(cpu.mem_read(0x12cf0 + landing_source, 8)).hexdigest()
                    native = subprocess.check_output([str(args.helper.resolve()),
                        "--landing-digest", *map(str, (ax, bx, cx, dx))], text=True).strip()
                    if digest != native:
                        raise ValueError(f"Landing records differ for parameters {ax, bx, cx, dx}")
                    source = struct.unpack("<H", cpu.mem_read(0x12cf0 + 0x6df0 + 2 * 2, 2))[0]
                    if source != 0x3DE2:
                        raise ValueError("Unexpected GM panel source")
                    digest = hashlib.sha256(cpu.mem_read(0x12cf0 + source, 18)).hexdigest()
                    native = subprocess.check_output([str(args.helper.resolve()),
                        "--panel-digest", *map(str, (ax, bx, cx, dx))], text=True).strip()
                    if digest != native:
                        raise ValueError(f"Panel records differ for parameters {ax, bx, cx, dx}")
                    count += 1
    print(f"Landing and panel record comparisons={count}, differences=0")


if __name__ == "__main__":
    main()

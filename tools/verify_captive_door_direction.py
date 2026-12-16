#!/usr/bin/env python3
"""Check native heading conversion against local CAPPO forward and door gates."""
import argparse
from pathlib import Path
import struct
import subprocess
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DX,
        UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x7024:0x702D] != bytes.fromhex("8ac52a06845e250300"):
        raise ValueError("unexpected CAPPO door gate")
    mapping = list(map(int, subprocess.check_output(
        [str(args.native_helper.resolve()), "--directions"], text=True).split()))
    if sorted(mapping) != list(range(4)):
        raise ValueError("invalid native direction mapping")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    stopped = []

    def hook(uc, address, size, _):
        if address in (0x17050, 0x17054):
            stopped.append(address)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, hook)
    differences = 0
    for native, raw in enumerate(mapping):
        for door in range(4):
            for marker in (0, 0x80):
                stopped.clear()
                # Start at the real cell dispatcher, which strips bit 7.
                for offset, word in ((0x5E80, 10), (0x5E82, 12), (0x5E84, raw),
                                     (0x92FA, 0x60), (0x92FC, 0x60), (0x92CF, 1)):
                    cpu.mem_write(0x30000 + offset, struct.pack("<H", word))
                tx, ty = ((10, 11), (11, 12), (10, 13), (9, 12))[native]
                cpu.mem_write(0x30000 + 0x7CB3 + ty * 64 + tx,
                              bytes([0x10 + door + marker]))
                cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
                cpu.emu_start(0x16F53, 0x17080, count=100)
                if not stopped:
                    raise ValueError("door gate did not reach a boundary")
                differences += (stopped[0] == 0x17054) != (door == raw)
        # Compare the raw forward vector with the native cardinal heading.
        cpu.mem_write(0x35E84, struct.pack("<H", raw))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        for reg, value in ((UC_X86_REG_SP, 0xFFFC), (UC_X86_REG_BX, 0xFF0C),
                           (UC_X86_REG_CX, 10)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x12A8B, 0x17000, count=100)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("forward routine did not return")
        pos, = struct.unpack("<H", cpu.mem_read(0x35E95, 2))
        expected = ((10, 11), (11, 12), (10, 13), (9, 12))[native]
        differences += (pos & 255, pos >> 8) != expected
    print(f"Door and heading cases=36, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

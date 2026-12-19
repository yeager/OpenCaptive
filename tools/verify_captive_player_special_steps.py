#!/usr/bin/env python3
"""Compare active player special-step dispatch and facing with local CAPPO."""
import argparse
from pathlib import Path
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
        UC_X86_REG_DX, UC_X86_REG_BP, UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)

    image = bytearray(unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE")))
    if image[0x7db5:0x7db8] != bytes.fromhex("e8cce4"):
        raise ValueError("Unexpected CAPPO player movement entry")
    image[0x2340:0x2342] = bytes.fromhex("0030")
    image[0x11] = 5  # Skip the unrelated sound path.
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, bytes(image))
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    outcome = []

    def observe(machine, address, size, _):
        offset = address - 0x10000
        if offset == 0x7d0d:
            sp = machine.reg_read(UC_X86_REG_SP)
            ret = int.from_bytes(machine.mem_read(0x90000 + sp, 2), "little")
            machine.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            machine.reg_write(UC_X86_REG_IP, ret)
        elif offset in (0x7e19, 0x7ecf):
            outcome.append(offset == 0x7e19)
            machine.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, observe)
    native = list(map(int, subprocess.check_output(
        [str(args.helper.resolve()), "--special-steps"], text=True).split()))
    index = 0
    data = 0x30000
    for code in (0x1c, 0x1d, 0x26, 0x27, 0x30, 0x3c, 0x3d):
        for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
            for facing in range(4):
                for marker in range(2):
                    grid = bytearray([0x20] * 2048)
                    grid[(10 + dy) * 64 + 10 + dx] = code | marker << 7
                    cpu.mem_write(data + 0x7cb3, bytes(grid))
                    cpu.mem_write(data + 0x8cfd, b"\x03\x00")
                    cpu.mem_write(data + 0x5e84, facing.to_bytes(2, "little"))
                    cpu.mem_write(0x9fffa, bytes.fromhex("00000070"))
                    for reg, value in ((UC_X86_REG_SP, 0xfffa), (UC_X86_REG_CX, 10),
                            (UC_X86_REG_BX, 10), (UC_X86_REG_DX, direction),
                            (UC_X86_REG_AX, 0), (UC_X86_REG_BP, 0)):
                        cpu.reg_write(reg, value)
                    outcome.clear()
                    cpu.emu_start(0x17db5, 0x17000, count=10000)
                    if len(outcome) != 1:
                        raise ValueError("Original player continuation did not reach a boundary")
                    actual_facing = int.from_bytes(cpu.mem_read(data + 0x5e84, 2), "little") & 3
                    if native[index:index + 2] != [int(outcome[0]), actual_facing]:
                        raise ValueError(f"Player step mismatch at {code:02x}/{direction}/{facing}/{marker}: "
                            f"native={native[index:index + 2]}, original={[int(outcome[0]), actual_facing]}")
                    index += 2
    if index != len(native):
        raise ValueError("Unexpected native result count")
    print(f"Player special steps compared={index // 2}, differences=0")


if __name__ == "__main__":
    main()

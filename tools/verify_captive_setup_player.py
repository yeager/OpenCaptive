#!/usr/bin/env python3
"""Compare the setup or dungeon player movement gate with local CAPPO instructions."""
import argparse
from pathlib import Path
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    parser.add_argument("--mode", choices=("setup", "dungeon"), default="setup")
    parser.add_argument("--all-sources", action="store_true",
                        help="check all 128 origin codes instead of the four edge classes")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
        UC_X86_REG_DX, UC_X86_REG_BP, UC_X86_REG_DI, UC_X86_REG_SI, UC_X86_REG_CS,
        UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)

    image = bytearray(unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE")))
    if image[0x7db5:0x7db8] != bytes.fromhex("e8cce4"):
        raise ValueError("Unexpected CAPPO movement entry")
    image[0x2340:0x2342] = bytes.fromhex("0030")
    image[0x11] = 5
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, bytes(image))
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    data = 0x30000
    cpu.mem_write(data + 0x8cfd, (1 if args.mode == "setup" else 3).to_bytes(2, "little"))
    cpu.mem_write(data + 0x5e97, bytes([255]) * 80)
    command = [str(args.helper.resolve()), f"--{args.mode}-player"]
    if args.all_sources:
        command.append("--all-sources")
    native = list(map(int, subprocess.check_output(command, text=True).split()))
    outcome = []

    def observe(machine, address, _size, _):
        offset = address - 0x10000
        if offset in (0x7e19, 0x7ecf):
            outcome.append(int(offset == 0x7e19))
            machine.emu_stop()
        elif offset in (0x7d0d, 0x7ed2, 0x8b2c, 0xa029, 0xce1, 0x8b89):
            sp = machine.reg_read(UC_X86_REG_SP)
            ret = int.from_bytes(machine.mem_read(0x90000 + sp, 2), "little")
            machine.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            machine.reg_write(UC_X86_REG_IP, ret)

    cpu.hook_add(UC_HOOK_CODE, observe)
    index = differences = 0
    for source in (range(128) if args.all_sources else (0x20, 0x38, 0x39, 0x3a)):
        for code in range(128):
            for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
                for marker in range(2):
                    grid = bytearray([0x20] * 2048)
                    grid[10 * 64 + 10] = source
                    grid[(10 + dy) * 64 + 10 + dx] = code | marker << 7
                    cpu.mem_write(data + 0x7cb3, bytes(grid))
                    cpu.mem_write(data + 0x5d12, b"\x00\x00")
                    cpu.mem_write(0x9fffa, bytes.fromhex("00000070"))
                    for reg, value in ((UC_X86_REG_SP, 0xfffa), (UC_X86_REG_CX, 10),
                            (UC_X86_REG_BX, 10), (UC_X86_REG_DX, direction),
                            (UC_X86_REG_AX, 0), (UC_X86_REG_DI, 0),
                            (UC_X86_REG_SI, 0), (UC_X86_REG_BP, 0)):
                        cpu.reg_write(reg, value)
                    outcome.clear()
                    cpu.emu_start(0x17db5, 0x17000, count=10000)
                    if len(outcome) != 1 or index >= len(native):
                        raise ValueError("Movement did not reach a boundary")
                    if native[index] != outcome[0]:
                        if differences < 16:
                            print(f"Mismatch source={source:02x} target={code:02x} "
                                  f"direction={direction} marker={marker} "
                                  f"native={native[index]} original={outcome[0]}")
                        differences += 1
                    index += 1
    if index != len(native):
        raise ValueError("Unexpected native result count")
    print(f"{args.mode} player steps compared={index}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

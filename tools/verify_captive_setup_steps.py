#!/usr/bin/env python3
"""Compare setup-phase movement with local CAPPO, using fresh position records."""
import argparse
from pathlib import Path
import subprocess
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    parser.add_argument("--mode", choices=("setup", "dungeon"), default="setup")
    parser.add_argument("--all-sources", action="store_true",
                        help="compare every origin cell code, including unusual combinations")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
        UC_X86_REG_DX, UC_X86_REG_DI, UC_X86_REG_SI, UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)
    image = bytearray(unpack_lzexe(args.cappo.read_bytes()))
    if image[0x6284:0x6288] != bytes.fromhex("53518aeb") or image[0x233f:0x2342] != bytes.fromhex("b83f0e"):
        raise ValueError("unexpected CAPPO movement helper")
    image[0x2340:0x2342] = bytes.fromhex("0030")
    command = [str(args.helper.resolve()), f"--{args.mode}-direct"]
    if args.all_sources:
        command.append("--all-sources")
    native = list(map(int, subprocess.check_output(command, text=True).split()))
    sources = range(128) if args.all_sources else (0, 0x38, 0x39, 0x3a)
    if len(native) != len(sources) * 128 * 4 * 2:
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, bytes(image))
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    data = 0x30000
    cpu.mem_write(data + 0x8cfd, (1 if args.mode == "setup" else 3).to_bytes(2, "little"))
    cpu.mem_write(data + 0x5e97, bytes([255]) * 80)
    origin = 10 * 64 + 10
    differences = index = 0
    for source in sources:
        cpu.mem_write(data + 0x7cb3 + origin, bytes([source]))
        for code in range(128):
            for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
                for marker in range(2):
                    target = (10 + dy) * 64 + 10 + dx
                    cpu.mem_write(data + 0x7cb3 + target, bytes([code | marker << 7]))
                    cpu.mem_write(0x9fffc, b"\x00\x70")
                    for reg, value in ((UC_X86_REG_SP, 0xfffc), (UC_X86_REG_CX, 10),
                        (UC_X86_REG_BX, 10), (UC_X86_REG_DX, direction),
                        (UC_X86_REG_AX, 0), (UC_X86_REG_DI, 0), (UC_X86_REG_SI, 0)):
                        cpu.reg_write(reg, value)
                    cpu.emu_start(0x16284, 0x17000, count=3000)
                    if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                        raise ValueError("CAPPO movement did not return")
                    status = (cpu.reg_read(UC_X86_REG_CX) >> 8) & 255
                    # The player continuation at 7E5B allows FA/FB/FD
                    # through 7DC0. Setup mode retains its own gate.
                    blocked = bool(marker or (status >= 0x80 and
                        (args.mode == "setup" or status not in (0xFA, 0xFB, 0xFD))))
                    if native[index] != blocked:
                        if differences < 16:
                            print(f"Mismatch source={source:02x} target={code:02x} "
                                  f"direction={direction} marker={marker} "
                                  f"native_blocked={native[index]} original_blocked={int(blocked)}")
                        differences += 1
                    index += 1
                    cpu.mem_write(data + 0x7cb3 + target, b"\x00")
    print(f"{args.mode} movement cases={index}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

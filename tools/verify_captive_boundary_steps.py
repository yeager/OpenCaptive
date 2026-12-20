#!/usr/bin/env python3
"""Compare native phase-three boundary steps with locally emulated CAPPO."""
import argparse
from pathlib import Path
import subprocess

from verify_captive_gm_map import (load_gm_image, original_map_bytes,
                                   read_dos_executable, unpack_lzexe)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gm", type=Path)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    parser.add_argument("params", nargs="+", type=int, help="AX BX CX DX, repeat for more cases")
    args = parser.parse_args()
    if len(args.params) % 4 or any(not 0 <= p <= 65535 for p in args.params):
        parser.error("provide groups of four 16-bit words")
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
        UC_X86_REG_DX, UC_X86_REG_DI, UC_X86_REG_SI, UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)
    gm = load_gm_image(read_dos_executable(args.gm, "GM.EXE"))
    image = bytearray(unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE")))
    if image[0x6284:0x6288] != bytes.fromhex("53518aeb") or \
       image[0x233f:0x2342] != bytes.fromhex("b83f0e"):
        raise ValueError("unexpected CAPPO helper")
    image[0x2340:0x2342] = bytes.fromhex("0030")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, bytes(image))
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    checked = differences = sealed = 0
    for i in range(0, len(args.params), 4):
        params = args.params[i:i + 4]
        cells, _, _, x = original_map_bytes(gm, params, include_boundary=True)
        if x >= 64:
            raise ValueError("invalid boundary")
        native = list(map(int, subprocess.check_output(
            [str(args.helper.resolve()), "--generated-boundary-steps", *map(str, params)],
            text=True).split()))
        if len(native) != 6 or native[:2] != [x, 0]:
            raise ValueError("boundary coordinate mismatch")
        data = 0x30000
        cpu.mem_write(data + 0x8cfd, b"\x03\x00")
        cpu.mem_write(data + 0x5e97, bytes([255]) * 80)
        cpu.mem_write(data + 0x7cb3, cells)
        blocked_count = 0
        for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
            nx, ny = x + dx, dy
            if not (0 <= nx < 64 and 0 <= ny < 32):
                blocked = True
            else:
                cpu.mem_write(0x9fffc, b"\x00\x70")
                for reg, value in ((UC_X86_REG_SP, 0xfffc), (UC_X86_REG_CX, x),
                    (UC_X86_REG_BX, 0), (UC_X86_REG_DX, direction),
                    (UC_X86_REG_AX, 0), (UC_X86_REG_DI, 0), (UC_X86_REG_SI, 0)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x16284, 0x17000, count=3000)
                if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                    raise ValueError("CAPPO movement did not return")
                target = cpu.mem_read(data + 0x7cb3 + ny * 64 + nx, 1)[0]
                blocked = bool(cpu.reg_read(UC_X86_REG_CX) & 0x8000 or target & 0x80)
            blocked_count += blocked
            differences += bool(native[direction + 2]) != blocked
            checked += 1
        sealed += blocked_count == 4
    print(f"Boundary steps={checked}, differences={differences}, fully blocked boundaries={sealed}")
    # Execute the post-EXEC initialization with DOS returning immediately.
    # This checks the facing reset independently of movement classification.
    facing = list(map(int, subprocess.check_output(
        [str(args.helper.resolve()), "--setup-facing"], text=True).split()))
    interrupts = []

    def dos_return(uc, number, _):
        if number != 0x21 or uc.reg_read(UC_X86_REG_AX) >> 8 != 0x4b:
            raise ValueError("unexpected DOS interrupt")
        interrupts.append(number)

    cpu.hook_add(UC_HOOK_INTR, dos_return)
    facing_address = 0xe3f0 + 0x5e84
    for initial in range(4):
        cpu.mem_write(facing_address, bytes([initial, 0]))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.emu_start(0x10dbc, 0x17000, count=3000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("CAPPO setup did not return")
        differences += int.from_bytes(cpu.mem_read(facing_address, 2), "little") != facing[initial]
    if len(interrupts) != 4:
        raise ValueError("CAPPO setup did not execute DOS call")
    print(f"Setup facing cases=4, total differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

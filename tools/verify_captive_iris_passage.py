#!/usr/bin/env python3
"""Check the player movement gate for iris map cells in local CAPPO.

The effect calls on the blocked path are intercepted. This checks the
continuation's return value, not the effects or a complete live campaign.
"""
import argparse
import hashlib
from pathlib import Path
import re

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local packed CAPPO.EXE")
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
        UC_X86_REG_DX, UC_X86_REG_DI, UC_X86_REG_SI, UC_X86_REG_CS,
        UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)

    source = (Path(__file__).resolve().parents[1] /
              "src/data/captive_cappo_navigation_data.c").read_text()
    expected = re.search(r'define CAPPO_PACKED_SHA256\s*\\\s*"([0-9a-f]{64})"', source)
    packed = args.cappo.read_bytes()
    if not expected or hashlib.sha256(packed).hexdigest() != expected[1]:
        raise ValueError("unrecognized CAPPO executable")
    image = bytearray(unpack_lzexe(packed))
    if (image[0x6284:0x6288] != bytes.fromhex("53518aeb") or
            image[0x7db5:0x7db8] != bytes.fromhex("e8cce4") or
            image[0x233f:0x2342] != bytes.fromhex("b83f0e")):
        raise ValueError("unexpected CAPPO movement entry")
    # Redirect the helper's data-segment switch to the synthetic dungeon.
    image[0x2340:0x2342] = bytes.fromhex("0030")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, bytes(image))
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    calls = []

    def intercept(machine, address, size, _):
        offset = address - 0x10000
        # These presentation/effect calls are outside the movement gate.
        if offset not in (0x7ed2, 0x8b2c, 0xa029):
            return
        calls.append(offset)
        sp = machine.reg_read(UC_X86_REG_SP)
        ret = int.from_bytes(machine.mem_read(0x90000 + sp, 2), "little")
        machine.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
        machine.reg_write(UC_X86_REG_IP, ret)

    cpu.hook_add(UC_HOOK_CODE, intercept)
    checked = 0
    data = 0x30000
    for mode in (1, 2, 3):
        for code in (0x44, 0x4c):
            for marker in (0, 0x80):
                for direction, (dx, dy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
                    cells = bytearray([0x20] * 2048)
                    cells[(10 + dy) * 64 + 10 + dx] = code | marker
                    cpu.mem_write(data + 0x7cb3, bytes(cells))
                    cpu.mem_write(data + 0x8cfd, mode.to_bytes(2, "little"))
                    # Supply the two stack words consumed by the caller.
                    cpu.mem_write(0x9fffa, bytes.fromhex("00000070"))
                    for reg, value in ((UC_X86_REG_SP, 0xfffa),
                            (UC_X86_REG_CX, 10), (UC_X86_REG_BX, 10),
                            (UC_X86_REG_DX, direction), (UC_X86_REG_AX, 0xffff),
                            (UC_X86_REG_DI, 0), (UC_X86_REG_SI, 0)):
                        cpu.reg_write(reg, value)
                    calls.clear()
                    cpu.emu_start(0x17db5, 0x17000, count=1000)
                    if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                        raise AssertionError(f"movement gate did not return: mode={mode} code={code:x} marker={marker:x} direction={direction} ip={cpu.reg_read(UC_X86_REG_IP):x}")
                    if cpu.reg_read(UC_X86_REG_AX) != 0:
                        raise AssertionError("iris movement was not rejected")
                    if calls != [0x7ed2, 0x8b2c, 0xa029, 0x8b2c, 0xa029]:
                        raise AssertionError("unexpected blocked movement continuation")
                    if bytes(cpu.mem_read(data + 0x7cb3, 2048)) != cells:
                        raise AssertionError("movement gate changed the map")
                    checked += 1
    print(f"CAPPO iris movement gate cases={checked}, rejected={checked}")


if __name__ == "__main__":
    main()

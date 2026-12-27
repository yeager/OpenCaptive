#!/usr/bin/env python3
"""Compare 6EA3 record retirement with local CAPPO, without exporting data."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP, UC_X86_REG_DI)

    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if image[0x6ea3:0x6ea6] != bytes.fromhex("e89b06"):
        raise ValueError("Unexpected CAPPO continuation entry")
    rng = random.Random(0x6ea3)
    cases = []
    for i in range(600):
        position = (rng.randrange(32) << 8) | rng.randrange(64)
        gate = i % 2
        busy = 1 if i % 5 == 0 else 0
        counter = rng.randrange(256)
        records = []
        for j in range(4):
            p = position if rng.randrange(3) else 0xffff
            records.append((p, rng.randrange(256), rng.randrange(256), rng.randrange(2)))
        cell = (0x24 | (i & 1) | (i & 0x80)) if i % 3 else rng.randrange(256)
        cases.append((position, gate, busy, counter, cell, records))
    payload = "".join(" ".join(map(str, (p, g, b, c, cell, *(v for r in rs for v in r)))) + "\n"
                      for p, g, b, c, cell, rs in cases)
    native = subprocess.check_output([str(args.helper.resolve()), "--passage-continue"],
                                     input=payload, text=True).splitlines()
    if len(native) != len(cases):
        raise ValueError("Unexpected native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_ES, 0x3000), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    ordinals = []

    def observe(machine, address, size, _):
        offset = address - 0x10000
        if offset not in (0x86c4, 0x6eff):
            return
        if offset == 0x86c4:
            machine.reg_write(UC_X86_REG_DI, 0x8dc7)
        else:
            ax = machine.reg_read(UC_X86_REG_AX)
            ordinals.append(min(ax, 255))
        sp = machine.reg_read(UC_X86_REG_SP)
        ret = int.from_bytes(machine.mem_read(0x90000 + sp, 2), "little")
        machine.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
        machine.reg_write(UC_X86_REG_IP, ret)

    cpu.hook_add(UC_HOOK_CODE, observe)
    for (pos, gate, busy, counter, cell, records), line in zip(cases, native):
        def word(offset, value):
            cpu.mem_write(0x30000 + offset, struct.pack("<H", value))
        word(0x5e95, pos)
        word(0x8d73, gate)
        word(0x8dc7 + 0x32, busy)
        cpu.mem_write(0x30000 + 0x8dc7 + 9, bytes([counter]))
        for i, (p, d, f, a) in enumerate(records):
            cpu.mem_write(0x30000 + 0x93ae + 4*i, struct.pack("<HBB", p, d, f))
            cpu.mem_write(0x30000 + 0x93be + i, bytes([a]))
        cell_address = 0x30000 + 0x7cb3 + (pos >> 8)*64 + (pos & 255)
        cpu.mem_write(cell_address, bytes([cell]))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        ordinals.clear()
        cpu.emu_start(0x16ea3, 0x17000, count=3000)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("Continuation did not return")
        actual = []
        for i in range(4):
            p, d, f = struct.unpack("<HBB", cpu.mem_read(0x393ae + 4*i, 4))
            a = cpu.mem_read(0x393be + i, 1)[0]
            actual.extend((p, d, f, a))
        expected = list(map(int, line.split()))
        actual_cell = cpu.mem_read(cell_address, 1)[0]
        if expected[-16:] != actual or expected[-18:-16] != [len(ordinals), actual_cell]:
            raise ValueError("Continuation record mismatch")
        indices = [i for i in range(4) if records[i][0] == pos][:len(ordinals)]
        if expected[:-18] != [v for pair in zip(indices, ordinals) for v in pair]:
            raise ValueError("Continuation placement mismatch")
    print(f"Passage continuations compared={len(cases)}, differences=0")


if __name__ == "__main__":
    main()

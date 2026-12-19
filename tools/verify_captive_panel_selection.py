#!/usr/bin/env python3
"""Compare the nine-record panel selection gate with local CAPPO."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_IP)

    image = unpack_lzexe(read_dos_executable(args.cappo_exe, "CAPPO.EXE"))
    if image[0x7855:0x785a] != bytes.fromhex("833efd8c03"):
        raise ValueError("unexpected CAPPO panel entry")
    rng = random.Random(7855)
    cases = []
    for i in range(1000):
        position = rng.randrange(65536)
        records = [rng.randrange(65536) for _ in range(9)]
        if i % 4:
            records[(i // 4) % 9] = position
        if i % 7 == 0:
            records[0] = records[8] = position
        cases.append((3 if i % 5 else rng.choice((0, 1, 2, 4, 65535)),
                      position, *records))
    native = subprocess.check_output([str(args.native_helper.resolve()), "--panel"],
        input="".join(" ".join(map(str, case)) + "\n" for case in cases),
        text=True).splitlines()
    if len(native) != len(cases):
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    cpu.reg_write(UC_X86_REG_SS, 0x9000)
    result = {}

    def hook(uc, address, size, _):
        if address == 0x17891:
            result["dialog"] = True
            uc.emu_stop()
        elif address == 0x16ff6:
            result["rejected"] = True
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, hook)
    differences = 0
    for case, line in zip(cases, native):
        phase, position, *records = case
        for offset, value in ((0x8cfd, phase), (0x5e95, position),
                              *((0x600b + 2 * i, v) for i, v in enumerate(records))):
            cpu.mem_write(0x30000 + offset, struct.pack("<H", value))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        result.clear()
        cpu.emu_start(0x17855, 0x17000, count=200)
        if not result and cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("panel gate did not return")
        selection = (int.from_bytes(cpu.mem_read(0x38d03, 2), "little")
                     if result.get("dialog") else 0)
        differences += int(line) != selection
    print(f"Panel selection cases={len(cases)}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Compare common computer controls against a local CAPPO executable."""
import argparse
from collections import Counter
from pathlib import Path
import struct
import subprocess

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
        UC_X86_REG_SP, UC_X86_REG_IP, UC_X86_REG_CX, UC_X86_REG_DX)

    image = unpack_lzexe(read_dos_executable(args.cappo_exe, "CAPPO.EXE"))
    if image[0xa9d3:0xa9d6] != bytes.fromhex("83f94c"):
        raise ValueError("unexpected CAPPO computer control entry")
    # Compare common back strips and initial-page tabs.
    cases = [(p, x, y) for p in range(10) for x in (76, 100, 130)
             for y in (0, 40, 75, 76, 78)]
    cases += [(0, 100, y) for y in range(121, 157)]
    cases += [(p, x, y) for p in range(1, 7) for x in (0, 75, 100, 131, 319)
              for y in (149, 152, 156)]
    native = subprocess.check_output([str(args.helper.resolve())],
        input="".join(f"{p} {x} {y}\n" for p, x, y in cases), text=True).splitlines()
    if len(native) != len(cases):
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)

    def stop_before_close_call(uc, address, size, _):
        if address == 0x1aa0e:
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop_before_close_call)
    differences = 0
    for (page, x, y), line in zip(cases, native):
        cpu.mem_write(0x38d03, struct.pack("<HH", 1, page))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_CX, x)
        cpu.reg_write(UC_X86_REG_DX, y)
        # Enter the initial-page tab handler for the tab strip.
        handlers = (0xaa1e, 0xabca, 0xaac5, 0xaa7a, 0xaa43, 0xab03, 0xab3b)
        start = 0x10000 + (handlers[page] if y >= 121 else 0xa9d3)
        cpu.emu_start(start, 0x17000, count=100)
        ip = cpu.reg_read(UC_X86_REG_IP)
        if ip not in (0x7000, 0xaa0e):
            raise ValueError(f"unexpected stop {ip:04x}")
        panel, actual_page = struct.unpack("<HH", cpu.mem_read(0x38d03, 4))
        differences += (panel, actual_page) != tuple(map(int, line.split()))
    # AA43 also rejects clicks on the displayed roster to the right of the
    # numbered controls. Include the whole canvas width at boundary rows.
    selection_cases = [(s, x, y) for s in range(5)
                       for x in range(320) for y in (79, 120, 123, 124, 125, 132, 133, 134, 148, 149, 156)]
    selection_native = subprocess.check_output(
        [str(args.helper.resolve()), "--selection"],
        input="".join(f"{s} {x} {y}\n" for s, x, y in selection_cases), text=True
    ).splitlines()
    if len(selection_native) != len(selection_cases):
        raise ValueError("invalid selection result count")
    selection_differences = Counter()
    for (selected, x, y), line in zip(selection_cases, selection_native):
        cpu.mem_write(0x38d03, struct.pack("<HH", 1, 4))
        cpu.mem_write(0x38d41, struct.pack("<H", selected))
        cpu.mem_write(0x9fffc, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_CX, x)
        cpu.reg_write(UC_X86_REG_DX, y)
        cpu.emu_start(0x1aa43, 0x17000, count=100)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("unexpected entry selection stop")
        panel, page = struct.unpack("<HH", cpu.mem_read(0x38d03, 4))
        entry = int.from_bytes(cpu.mem_read(0x38d41, 2), "little")
        if (panel, page, entry) != tuple(map(int, line.split())):
            if not selection_differences[y]:
                print(f"Selection mismatch row={y} x={x} selected={selected} original={(panel, page, entry)} native={line.strip()}")
            differences += 1
            selection_differences[y] += 1
    activation = subprocess.check_output([str(args.helper.resolve()), "--activate"],
        input="0\n1\n2\n3\n4\n", text=True).splitlines()
    if len(activation) != 5:
        raise ValueError("invalid activation result count")
    def stop_before_droid_refresh(uc, address, size, _):
        if address == 0x1af7d:
            uc.emu_stop()
    hook = cpu.hook_add(UC_HOOK_CODE, stop_before_droid_refresh, begin=0x1af7d, end=0x1af7d)
    for selected in range(1, 5):
        cpu.mem_write(0x38d05, struct.pack("<H", 4))
        cpu.mem_write(0x38d41, struct.pack("<H", selected))
        cpu.mem_write(0x38d0e, b"\x00")
        cpu.emu_start(0x1af54, 0x17000, count=100)
        page = int.from_bytes(cpu.mem_read(0x38d05, 2), "little")
        pointer = int.from_bytes(cpu.mem_read(0x38d3d, 2), "little")
        entry = int.from_bytes(cpu.mem_read(0x38d41, 2), "little")
        native_page, native_droid, native_entry = map(int, activation[selected].split())
        differences += (page, pointer, entry) != (native_page, 0x8dc7 + (native_droid - 1) * 0x10e, native_entry)
    cpu.hook_del(hook)
    print(f"Computer controls cases={len(cases)}, selections={len(selection_cases)}, activations=4, differences={differences}")
    if selection_differences:
        print(f"Selection differences by row: {dict(sorted(selection_differences.items()))}")
    return int(bool(differences))


if __name__ == "__main__":
    raise SystemExit(main())

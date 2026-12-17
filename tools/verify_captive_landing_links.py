#!/usr/bin/env python3
"""Compare the native tile-36 link handler with local CAPPO execution."""
import argparse
from pathlib import Path
import random
import struct
import subprocess
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                    UC_X86_REG_SP, UC_X86_REG_IP)

    image = unpack_lzexe(args.cappo.read_bytes())
    if image[0x47F0:0x47F3] != bytes.fromhex("be2f7c"):
        raise ValueError("unexpected CAPPO link handler")
    rng = random.Random(0x47F0)
    cases = []
    for i in range(500):
        source = rng.randrange(65536)
        if i % 4:
            source = rng.randrange(32) * 256 + rng.randrange(64)
        records = [(rng.randrange(65536), rng.randrange(65536), rng.randrange(65536))
                   for _ in range(16)]
        if i % 5:
            slot = rng.randrange(16)
            target = (rng.randrange(32) * 256 + rng.randrange(64)
                      if i % 3 else rng.randrange(65536))
            records[slot] = (source, target, records[slot][2])
            if slot < 15 and i % 7 == 0:
                records[slot + 1] = (source, 0, 0)
        cases.append((source, rng.randrange(256), records))
    data = "".join(f"{source} {seed} " + " ".join(
        str(v) for record in records for v in record) + "\n"
        for source, seed, records in cases)
    lines = subprocess.check_output([str(args.helper.resolve()), "--link"],
                                    input=data, text=True).splitlines()
    if len(lines) != len(cases):
        raise ValueError("invalid native result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    cpu.reg_write(UC_X86_REG_SS, 0x9000)
    observed = {}

    def hook(uc, address, size, _):
        if address == 0x1A081:
            observed["matched"] = 1
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, hook)
    differences = 0
    for (source, seed, records), line in zip(cases, lines):
        observed.clear()
        raw = b"".join(struct.pack("<HHH", *r) for r in records)
        grid = bytes((i * 37 + seed) & 255 for i in range(2048))
        cpu.mem_write(0x30000 + 0x7C2F, raw)
        cpu.mem_write(0x30000 + 0x7CB3, grid)
        cpu.mem_write(0x30000 + 0x5E80, bytes([source & 255]))
        cpu.mem_write(0x30000 + 0x5E82, bytes([source >> 8]))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x147F0, 0x17000, count=200)
        position = struct.unpack("<H", cpu.mem_read(0x35E95, 2))[0]
        result = bytes(cpu.mem_read(0x37C2F, 96))
        checksum = sum(cpu.mem_read(0x37CB3, 2048))
        expected = [observed.get("matched", 0), position, checksum, *result]
        differences += list(map(int, line.split())) != expected
    print(f"Landing link cases={len(cases)}, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

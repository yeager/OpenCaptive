#!/usr/bin/env python3
"""Compare effect-free slot expiration with local CAPPO code in Unicorn."""
import argparse
from pathlib import Path
import random
import subprocess

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_IP)

    module = unpack_lzexe(args.cappo.read_bytes())
    if module[0x4C96:0x4C9E] != bytes.fromhex("fe4c067503e97f01"):
        raise ValueError("unexpected slot update entry")
    records = [bytes((x, 7, source, high, 3, flags, timer, 9))
               for x in (0, 63, 128) for source in range(256)
               for high, flags, timer in ((0x81, 0x10, 1), (0x01, 0, 1), (0xFF, 0, 2))]
    result = subprocess.run([str(args.helper.resolve()), "--expire"],
        input="".join(" ".join(f"{b:02x}" for b in r) + "\n" for r in records),
        text=True, capture_output=True, check=True).stdout.splitlines()
    if len(result) != len(records):
        raise ValueError("invalid helper result count")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, module)
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    compared = 0
    for record, line in zip(records, result):
        fields = line.split()
        status = int(fields[0])
        actual = bytes.fromhex(" ".join(fields[1:]))
        expected_status = 0 if record[0] & 0x80 else (
            1 if record[6] == 1 and record[2] > 0x66 else 2)
        if status != expected_status:
            raise ValueError("unexpected native classification")
        if status != 1:
            if actual != record:
                raise ValueError("deferred slot changed")
            continue
        cpu.mem_write(0x35EF5, record)
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
        cpu.emu_start(0x14C96, 0x17000, count=100)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("slot update did not return")
        # Execute the caller's post-update byte-3 cleanup as well.
        cpu.emu_start(0x15054, 0x1505E, count=30)
        if bytes(cpu.mem_read(0x35EF5, 8)) != actual:
            raise ValueError("slot expiration differs from CAPPO")
        compared += 1
    print(f"Effect-free expirations compared={compared}, differences=0")
    # Compare complete passes whose records all have known effects. Relocate
    # the DS immediate as the DOS loader would when loading at 1000h.
    cpu.mem_write(0x15036, b"\x3f\x1e")
    rng = random.Random(42)
    for trial in range(64):
        gate = trial % 2
        ring = bytearray()
        for _ in range(32):
            record = bytearray(rng.randrange(256) for _ in range(8))
            if rng.randrange(2):
                record[0] |= 0x80
            else:
                record[0] &= 0x7f
                record[2] = rng.randrange(0x67, 256)
                record[6] = 1
            ring.extend(record)
        payload = " ".join(f"{b:02x}" for b in bytes([gate]) + ring)
        line = subprocess.run([str(args.helper.resolve()), "--expire-pass"],
            input=payload, text=True, capture_output=True, check=True).stdout.split()
        if line[:2] != ["1", "256"]:
            raise ValueError("unexpected pass classification")
        actual = bytes.fromhex(" ".join(line[2:]))
        base = 0x1E3F0
        cpu.mem_write(base + 0x5EF5, bytes(ring))
        cpu.mem_write(base + 0x92C4, bytes([gate]))
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.emu_start(0x15035, 0x17000 if gate else 0x15063, count=2000)
        if gate and cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("gated pass did not return")
        if bytes(cpu.mem_read(base + 0x5EF5, 256)) != actual:
            raise ValueError("slot pass differs from CAPPO")
    print("Complete effect-free passes compared=64, differences=0")


if __name__ == "__main__":
    main()

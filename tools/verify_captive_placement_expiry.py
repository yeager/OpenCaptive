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
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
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
            1 if record[6] == 1 and record[2] > 0x66 else
            3 if not record[5] & 0x10 and record[6] != 1 and
            (record[2] in (0x6F, 0x71) or record[2] == 0x6A and record[4]) else 2)
        if status != expected_status:
            raise ValueError("unexpected native classification")
        if status not in (1, 3):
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
    # Compare non-expiring paths which return without invoking another routine.
    updates = [bytes((23, 17, source, high, value, flags, timer, 9))
               for source in (0x6A, 0x6F, 0x71)
               for high, value, flags in ((0x81, 4, 0), (0xFF, 1, 0xEF))
               for timer in range(256) if timer != 1]
    result = subprocess.run([str(args.helper.resolve()), "--expire"],
        input="".join(" ".join(f"{b:02x}" for b in r) + "\n" for r in updates),
        text=True, capture_output=True, check=True).stdout.splitlines()
    if len(result) != len(updates):
        raise ValueError("invalid update result count")
    for record, line in zip(updates, result):
        fields = line.split()
        if fields[0] != "3":
            raise ValueError("unexpected update classification")
        cpu.mem_write(0x35EF5, record)
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
        cpu.emu_start(0x14C96, 0x17000, count=100)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError("slot update did not return")
        cpu.emu_start(0x15054, 0x1505E, count=30)
        if bytes(cpu.mem_read(0x35EF5, 8)) != bytes.fromhex(" ".join(fields[1:])):
            raise ValueError("non-expiring update differs from CAPPO")
    print(f"Effect-free updates compared={len(updates)}, differences=0")
    # The flagged continuation requests a redraw for these records. The
    # native renderer redraws each frame, so intercept only that drawing call.
    redraws = [0]
    def skip_redraw(uc, address, size, user_data):
        sp = uc.reg_read(UC_X86_REG_SP)
        target = int.from_bytes(uc.mem_read(0x90000 + sp, 2), "little")
        uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xFFFF)
        uc.reg_write(UC_X86_REG_IP, target)
        redraws[0] += 1
    hook = cpu.hook_add(UC_HOOK_CODE, skip_redraw, begin=0x1A029, end=0x1A029)
    flagged = [bytes((23, 17, source, high, 0, flags, timer, 9))
               for source in (0x60, 0x61, 0x6C) for high in (0x01, 0x81, 0xFF)
               for flags in range(256) if flags & 0x10
               for timer in (0, 2, 255)]
    result = subprocess.run([str(args.helper.resolve()), "--expire"],
        input="".join(" ".join(f"{b:02x}" for b in r) + "\n" for r in flagged),
        text=True, capture_output=True, check=True).stdout.splitlines()
    if len(result) != len(flagged):
        raise ValueError("invalid flagged result count")
    for record, line in zip(flagged, result):
        fields = line.split()
        if fields[0] != "3":
            raise ValueError("unexpected flagged classification")
        cpu.mem_write(0x35EF5, record)
        cpu.mem_write(0x9FFFC, b"\x00\x70")
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_SI, 0x5EF5)
        before = redraws[0]
        cpu.emu_start(0x14C96, 0x17000, count=150)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000 or redraws[0] != before + 1:
            raise ValueError("unexpected flagged continuation")
        cpu.emu_start(0x15054, 0x1505E, count=30)
        if bytes(cpu.mem_read(0x35EF5, 8)) != bytes.fromhex(" ".join(fields[1:])):
            raise ValueError("flagged update differs from CAPPO")
    cpu.hook_del(hook)
    print(f"Flagged redraw updates compared={len(flagged)}, differences=0")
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
                if rng.randrange(2):
                    record[2] = rng.choice((0x6A, 0x6F, 0x71))
                    record[4] = 1
                    record[5] &= ~0x10
                    record[6] = rng.choice((0, *range(2, 256)))
                else:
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

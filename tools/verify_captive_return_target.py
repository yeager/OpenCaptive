#!/usr/bin/env python3
"""Verify the GM-to-CAPPO return word using local originals and CPU emulation."""
import argparse
import hashlib
from pathlib import Path
import random
import struct
import subprocess

from verify_captive_gm_map import original_map_bytes, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gm_exe", type=Path)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    sweep = parser.add_mutually_exclusive_group()
    sweep.add_argument("--landing-sweep", action="store_true")
    sweep.add_argument("--reserved-sweep", action="store_true",
                       help="verify reserved-world maps and entry words for varied seeds")
    parser.add_argument("--reserved-extra", type=int, default=0, metavar="COUNT",
                        help="append deterministic random reserved-world cases")
    parser.add_argument("--sweep-cx", type=lambda s: int(s, 0), default=2,
                        help="GM selector for the first-world sweep (default: 2)")
    parser.add_argument("--all-iris", action="store_true",
                        help="also compare iris tables outside the landing domain")
    parser.add_argument("--cross-check-copy", action="store_true",
                        help="independently compare copied maps with the GM output")
    args = parser.parse_args()
    if not 0 <= args.sweep_cx <= 65535:
        parser.error("sweep selector must be a 16-bit word")
    if not 0 <= args.reserved_extra <= 65536 or (args.reserved_extra and not args.reserved_sweep):
        parser.error("--reserved-extra requires --reserved-sweep and a count from 0 to 65536")
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_EFLAGS,
        UC_X86_REG_IP)

    gm_image = unpack_lzexe(args.gm_exe.read_bytes())
    gm = bytearray(gm_image)
    cappo = unpack_lzexe(args.cappo_exe.read_bytes())
    # CAPPO's descriptor table starts with map and header copies. Relocate
    # their destination segments to an isolated emulated data segment.
    descriptors = bytearray(cappo[0xE3F0 + 0x1204:0xE3F0 + 0x122E])
    if struct.unpack_from("<3H", descriptors) != (0x7CB3, 0xE3F, 0x820) or \
       struct.unpack_from("<3H", descriptors, 6) != (0x7C8F, 0xE3F, 0x22):
        raise ValueError("unexpected CAPPO copy descriptors")
    if struct.unpack_from("<3H", descriptors, 0x1E) != (0x61B5, 0xE3F, 0x20):
        raise ValueError("unexpected CAPPO iris descriptor")
    for i in range(6):
        struct.pack_into("<H", descriptors, i * 6 + 2, 0x5000)
    struct.pack_into("<H", descriptors, 0x28, 0xFFFF)
    if gm[0x26:0x28] != bytes.fromhex("cf02"):
        raise ValueError("unexpected GM startup")
    gm[0x26:0x28] = struct.pack("<H", 0x12CF)
    if gm[0xC5:0xC8] != bytes.fromhex("b8cf02"):
        raise ValueError("unexpected GM copy segment")
    gm[0xC6:0xC8] = struct.pack("<H", 0x12CF)
    cases = ([(0, b, args.sweep_cx, 0) for b in range(150)] if args.landing_sweep else
             [(0, 0, 2, 0), (2, 42, 2, 0), (1, 0, 0, 0),
              (7, 1, 0, 0), (0x15, 0, 1, 1)])
    if args.reserved_sweep:
        rng = random.Random(0xE2B5)
        seeds = list(range(16)) + [31, 63, 127, 255, 511, 1023, 32767, 65535]
        seeds += [rng.randrange(65536) for _ in range(40)]
        cases = [((seed * 11 + 10) & 0xFFFF, rng.randrange(65536), 1, seed)
                 for seed in seeds]
        extra_rng = random.Random(77731)
        for _ in range(args.reserved_extra):
            seed = extra_rng.randrange(65536)
            cases.append(((seed * 11 + 10) & 0xFFFF, extra_rng.randrange(65536), 1, seed))
    mismatches = 0
    cell_differences = marker_differences = wall_differences = 0
    for params in cases:
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0x10000, bytes(gm))
        cpu.mem_write(0x4F0, struct.pack("<2H4H", 0x1204, 0x5000, *params))
        cpu.mem_write(0x51204, bytes(descriptors))
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0),
                           (UC_X86_REG_ES, 0), (UC_X86_REG_SS, 0x9000),
                           (UC_X86_REG_SP, 0xFFFE), (UC_X86_REG_EFLAGS, 2)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x10008, 0x100BC, count=20_000_000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xBC:
            raise ValueError("GM did not reach copy boundary")
        cpu.emu_start(0x100BC, 0x100ED, count=100_000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xED:
            raise ValueError("GM did not finish header copy")
        target = struct.unpack("<H", cpu.mem_read(0x50000 + 0x7CAF, 2))[0]
        native = int(subprocess.check_output(
            [str(args.native_helper.resolve()), "--return-target", *map(str, params)],
            text=True))
        if target != native:
            print(f"Mismatch {params}: copied={target}, native={native}")
        mismatches += target != native
        if args.reserved_sweep:
            copied = cpu.mem_read(0x50000 + 0x7CB3, 2048)
            if args.cross_check_copy:
                generated, _, _ = original_map_bytes(gm_image, params)
                if copied != generated:
                    raise ValueError(f"GM output and CAPPO copy disagree for {params}")
            copied_map = hashlib.sha256(copied).hexdigest()
            native_map = subprocess.check_output(
                [str(args.native_helper.resolve()), *map(str, params)], text=True).split()[0]
            if copied_map != native_map:
                masks = subprocess.check_output(
                    [str(args.native_helper.resolve()), "--map-masks", *map(str, params)],
                    text=True).split()
                expected_masks = [hashlib.sha256(bytes(b & mask for b in copied)).hexdigest()
                                  for mask in (0x7F, 0x80)]
                expected_masks.append(hashlib.sha256(
                    bytes((b & 0x7F) > 0x1A for b in copied)).hexdigest())
                if len(masks) != len(expected_masks):
                    raise ValueError("Invalid native map fingerprints")
                cells, markers, walls = (a != b for a, b in zip(masks, expected_masks))
                cell_differences += cells
                marker_differences += markers
                wall_differences += walls
                rows = []
                if walls:
                    native_rows = subprocess.check_output(
                        [str(args.native_helper.resolve()), "--wall-rows", *map(str, params)],
                        text=True).split()
                    if len(native_rows) != 32:
                        raise ValueError("Invalid native wall rows")
                    for y in range(32):
                        row = bytes((b & 0x7F) > 0x1A for b in copied[y * 64:(y + 1) * 64])
                        if hashlib.sha256(row).hexdigest() != native_rows[y]:
                            rows.append(y)
                print(f"Reserved map mismatch {params}: cells={cells}, markers={markers}, "
                      f"walls={walls}, wall rows={rows}")
                mismatches += 1
        # The default covers the native landing handoff domain. Other
        # selectors can be investigated explicitly without claiming parity.
        if args.all_iris or (params[0] == 0 and params[2:] == (2, 0)):
            iris_digest = hashlib.sha256(cpu.mem_read(0x50000 + 0x61B5, 0x20)).hexdigest()
            native_iris = subprocess.check_output(
                [str(args.native_helper.resolve()), "--iris-digest", *map(str, params)],
                text=True).strip()
            if iris_digest != native_iris:
                print(f"Iris table mismatch {params}")
            mismatches += iris_digest != native_iris
    label = "Reserved map and entry" if args.reserved_sweep else "Return target and iris"
    print(f"{label} cases={len(cases)}, differences={mismatches}")
    if args.reserved_sweep:
        print(f"Cell differences={cell_differences}, marker differences={marker_differences}, "
              f"wall differences={wall_differences}")
    return int(mismatches != 0)


if __name__ == "__main__":
    raise SystemExit(main())

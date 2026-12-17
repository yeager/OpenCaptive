#!/usr/bin/env python3
"""Compare a local CAPPO phase-1 setup target with the native GM waypoint."""
import argparse
from pathlib import Path
import struct
import subprocess


def read_setup_target(memory, segment):
    if len(memory) != 0x100000 or not 0 <= segment <= 0xFFFF:
        raise ValueError("expected a 1 MiB DOS dump and a 16-bit segment")
    base = segment * 16
    if base + 0x98E2 > len(memory):
        raise ValueError("CAPPO segment lies outside the dump")

    def word(offset):
        return struct.unpack_from("<H", memory, base + offset)[0]

    phase = word(0x8CFD)
    params = tuple(word(offset) for offset in (0x5E86, 0x92EC, 0x9320, 0x92E0))
    return phase, params, (word(0x8CF5), word(0x8CF7))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump", type=Path)
    parser.add_argument("segment", type=lambda s: int(s, 16))
    parser.add_argument("native_helper", type=Path)
    parser.add_argument("--map-helper", type=Path,
                        help="also compare the complete live map with native GM output")
    args = parser.parse_args()
    phase, params, target = read_setup_target(args.dump.read_bytes(), args.segment)
    if phase != 1 or params[2] != 2:
        print(f"Setup target not checked for phase={phase}, selector={params[2]}")
        return 2
    result = subprocess.check_output(
        [str(args.native_helper.resolve()), "--waypoint", *map(str, params)], text=True)
    native = tuple(map(int, result.split()))
    print(f"CAPPO setup target={target}, native waypoint={native}, GM words={params}")
    if target != native:
        return 1
    if args.map_helper:
        return subprocess.run([str(args.map_helper.resolve()), "--compare-gm",
                               str(args.dump), f"{args.segment:X}", *map(str, params)],
                              check=False).returncode
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

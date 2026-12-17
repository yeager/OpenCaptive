#!/usr/bin/env python3
"""Compare the return-map adjacent bytes in a local live CAPPO dump and EXE."""
import argparse
from pathlib import Path

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("dump", type=Path)
    parser.add_argument("--navigation-ds", required=True, type=lambda s: int(s, 16))
    args = parser.parse_args()
    module = unpack_lzexe(args.cappo_exe.read_bytes())
    memory = args.dump.read_bytes()
    start = args.navigation_ds * 16 + 0x8cb3
    module_start = 0xe3f * 16 + 0x8cb3
    if len(memory) != 0x100000 or args.navigation_ds < 0 or start + 32 > len(memory) or \
            module_start + 32 > len(module):
        parser.error("Expected a complete dump and bounded navigation segment")
    matches = sum(a == b for a, b in zip(memory[start:start + 32],
                                         module[module_start:module_start + 32]))
    print(f"Return-map adjacent bytes matching initial module: {matches}/32")
    return 0 if matches == 32 else 1


if __name__ == "__main__":
    raise SystemExit(main())

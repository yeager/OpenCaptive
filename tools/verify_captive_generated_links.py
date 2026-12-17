#!/usr/bin/env python3
"""Verify GM's link buffer and CAPPO's destination descriptor locally."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
from verify_captive_gm_map import original_map_bytes, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gm", type=Path)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("helper", type=Path)
    args = parser.parse_args()
    cappo = unpack_lzexe(args.cappo.read_bytes())
    descriptor = struct.unpack_from("<HHH", cappo, 0xE3F0 + 0x1252)
    if descriptor != (0x7C2F, 0x0E3F, 96):
        raise ValueError("unexpected CAPPO link descriptor")
    gm = unpack_lzexe(args.gm.read_bytes())
    differences = 0
    for ax in range(4):
        for bx in (0, 7, 42):
            params = (ax, bx, 1, 0)
            *_, links = original_map_bytes(gm, params, include_links=True)
            native = subprocess.check_output(
                [str(args.helper.resolve()), "--links-digest", *map(str, params)],
                text=True).strip()
            differences += native != hashlib.sha256(links).hexdigest()
    print(f"Generated link cases=12, differences={differences}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())

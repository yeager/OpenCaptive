#!/usr/bin/env python3
"""Compare native iris decoding with the local CAPPO combination lookup.

Original executable bytes remain in memory. The shared library must be built
from src/engine/captive_iris.c with the project's include directory.
"""
import argparse
import ctypes
import hashlib
from pathlib import Path
import re

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    source = (Path(__file__).resolve().parents[1] /
              "src/data/captive_cappo_navigation_data.c").read_text()
    expected_hash = re.search(r'define CAPPO_PACKED_SHA256\s*\\\s*"([0-9a-f]{64})"', source)
    packed = args.cappo.read_bytes()
    if not expected_hash or hashlib.sha256(packed).hexdigest() != expected_hash[1]:
        raise SystemExit("Unrecognized CAPPO executable")
    module = unpack_lzexe(packed)
    table_start = 0x0E3F * 16 + 0x9CEE
    if len(module) < table_start + 24:
        raise SystemExit("Truncated CAPPO module")
    library = ctypes.CDLL(str(args.library.resolve()))
    decode = library.captive_iris_sequence_from_record
    decode.argtypes = [ctypes.c_uint16, ctypes.POINTER(ctypes.c_uint8)]
    decode.restype = ctypes.c_bool
    for index in range(32):
        record = ((index & 15) << 12) | (index >> 4)
        sequence = (ctypes.c_uint8 * 4)()
        accepted = decode(record, sequence)
        if index >= 24:
            if accepted:
                raise SystemExit("Invalid index accepted")
            continue
        if not accepted or sorted(sequence) != list(range(4)):
            raise SystemExit("Invalid decoded sequence")
        # CAPPO appends each corner in two bits, then compares the upper
        # six bits with its table. The fourth corner is implicit.
        packed_input = index >> 4
        for ordinal, corner in enumerate(sequence[:3], 1):
            packed_input |= corner << (2 * ordinal)
        if packed_input & 0xFC != module[table_start + index] & 0xFC:
            raise SystemExit(f"CAPPO combination mismatch at index {index}")
    print("All 24 native iris combinations match local CAPPO lookup")


if __name__ == "__main__":
    main()

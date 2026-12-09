#!/usr/bin/env python3
"""Check whether CAPPO's live route handler resolved a point-list entry."""

from pathlib import Path
import os
import struct
import sys


DOS_MEMORY_SIZE = 0x100000
NAVIGATION_DS = int(os.environ.get("CAPPO_NAVIGATION_DS", "1663"), 16)
POINT_INDEX_OFFSET = 0x98DE
POINT_COUNT = 151


def main() -> int:
    if len(sys.argv) not in (2, 3):
        print(f"usage: {sys.argv[0]} MEMDUMP.BIN [EXPECTED_INDEX]", file=sys.stderr)
        return 2
    memory = Path(sys.argv[1]).read_bytes()
    if len(memory) != DOS_MEMORY_SIZE:
        print("CAPPO dump must be exactly 1048576 bytes", file=sys.stderr)
        return 2

    at = NAVIGATION_DS * 16 + POINT_INDEX_OFFSET
    point_index = struct.unpack_from("<H", memory, at)[0]
    if point_index == 0xFFFF:
        print("CAPPO route input reached the runtime, but its point lookup "
              f"remained unresolved (DS:{NAVIGATION_DS:04X}:98DE=FFFF)",
              file=sys.stderr)
        return 1
    if point_index >= POINT_COUNT:
        print(f"CAPPO route point index is outside the 151-entry lookup: "
              f"{point_index}", file=sys.stderr)
        return 1
    if len(sys.argv) == 3:
        try:
            expected_index = int(sys.argv[2], 0)
        except ValueError:
            print("EXPECTED_INDEX must be an integer", file=sys.stderr)
            return 2
        if expected_index < 0 or point_index != expected_index:
            print(f"CAPPO resolved point {point_index}, expected {expected_index}",
                  file=sys.stderr)
            return 1
    print(f"CAPPO route point lookup resolved index {point_index}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

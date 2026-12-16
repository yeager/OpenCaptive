#!/usr/bin/env python3
"""Reject local game media and saves in the Git index."""

import pathlib
import subprocess
import sys


MEDIA_SUFFIXES = frozenset(
    ".adf .anm .bat .bin .ctv .dat .dms .dsk .exe .img .iso .lha .lzh "
    ".mid .ocsv .pl4 .pl5 .ppm .rom .sav .save .st .zip .7z".split()
)
LOCAL_DIRECTORIES = frozenset(
    {".opencaptive", "reference-frames", "gamedata", "captivedebug", "captive-save-work"}
)


def is_local_media_path(name: str) -> bool:
    path = pathlib.PurePosixPath(name.lower())
    parts = path.parts
    return (
        bool(LOCAL_DIRECTORIES.intersection(parts))
        or parts[:2] == ("assets", "captive")
        or path.suffix in MEDIA_SUFFIXES
        or (parts[:2] == ("assets", "menu") and "cover" in path.name and path.suffix == ".png")
    )


def main() -> int:
    result = subprocess.run(["git", "ls-files", "--cached", "-z"],
                            check=True, stdout=subprocess.PIPE)
    names = [name.decode("utf-8", "surrogateescape") for name in result.stdout.split(b"\0") if name]
    rejected = [name for name in names if is_local_media_path(name)]
    for name in rejected:
        print(f"Local media must stay outside Git: {name}", file=sys.stderr)
    if rejected:
        return 1
    print("Git index contains no paths matching local media rules.")
    return 0


if __name__ == "__main__":
    sys.exit(main())

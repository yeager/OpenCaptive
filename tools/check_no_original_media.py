#!/usr/bin/env python3
"""Reject local game media and saves in the Git index."""

import argparse
import hashlib
import os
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


def local_file_hashes(directory: pathlib.Path) -> set[bytes]:
    if not directory.is_dir():
        raise ValueError(f"Local data directory not found: {directory}")
    hashes = set()
    def fail(error):
        raise error
    for root, dirs, files in os.walk(directory, onerror=fail, followlinks=False):
        dirs[:] = [name for name in dirs if not pathlib.Path(root, name).is_symlink()]
        for name in files:
            path = pathlib.Path(root, name)
            if path.is_symlink() or not path.is_file():
                continue
            digest = hashlib.sha256()
            with path.open("rb") as stream:
                for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(chunk)
            hashes.add(digest.digest())
    return hashes


def matching_index_blobs(entries, hashes):
    with subprocess.Popen(["git", "cat-file", "--batch"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as process:
        for oid, name in entries:
            process.stdin.write(oid + b"\n")
            process.stdin.flush()
            header = process.stdout.readline().split()
            if len(header) != 3 or header[1] != b"blob":
                raise ValueError("Could not read Git index blob")
            remaining = int(header[2])
            digest = hashlib.sha256()
            while remaining:
                chunk = process.stdout.read(min(remaining, 1024 * 1024))
                if not chunk:
                    raise ValueError("Incomplete Git index blob")
                digest.update(chunk)
                remaining -= len(chunk)
            if process.stdout.read(1) != b"\n":
                raise ValueError("Invalid Git index blob response")
            if digest.digest() in hashes:
                yield name


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local-data", type=pathlib.Path,
                        help="also compare index blobs with local files by SHA-256")
    args = parser.parse_args()
    result = subprocess.run(["git", "ls-files", "--stage", "-z"],
                            check=True, stdout=subprocess.PIPE)
    entries = []
    for entry in result.stdout.split(b"\0"):
        if not entry:
            continue
        metadata, raw_name = entry.split(b"\t", 1)
        mode, oid, stage = metadata.split()
        if stage != b"0":
            raise ValueError("Resolve unmerged index entries before checking")
        if mode in (b"100644", b"100755"):
            entries.append((oid, raw_name.decode("utf-8", "surrogateescape")))
    names = [name for _, name in entries]
    rejected = [name for name in names if is_local_media_path(name)]
    if args.local_data:
        rejected.extend(matching_index_blobs(entries, local_file_hashes(args.local_data)))
    for name in rejected:
        print(f"Local media must stay outside Git: {name}", file=sys.stderr)
    if rejected:
        return 1
    print("Git index contains no paths matching local media rules.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"Media check failed: {error}", file=sys.stderr)
        sys.exit(2)

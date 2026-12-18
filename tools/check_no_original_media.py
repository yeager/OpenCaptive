#!/usr/bin/env python3
"""Reject local game media and saves in the Git index."""

import argparse
import hashlib
import os
import pathlib
import posixpath
import subprocess
import sys


MEDIA_SUFFIXES = frozenset(
    ".adf .anm .bat .bin .ctv .dat .dms .dsk .exe .img .iso .lha .lzh "
    ".mid .ocsv .pl4 .pl5 .ppm .rom .sav .save .st .zip .7z "
    ".png .jpg .jpeg .bmp .gif .tif .tiff .webp .wav .ogg .mp3 .flac .mp4 .mov .avi .mkv".split()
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


def has_media_signature(prefix: bytes) -> bool:
    """Recognize common media and archive formats even after a rename."""
    signatures = (
        b"MZ", b"\x7fELF", b"PK\x03\x04", b"PK\x05\x06",
        b"7z\xbc\xaf\x27\x1c", b"\x1f\x8b", b"Rar!\x1a\x07",
        b"\x89PNG\r\n\x1a\n", b"\xff\xd8\xff", b"GIF87a", b"GIF89a",
        b"RIFF", b"OggS", b"fLaC", b"ID3",
        b"version https://git-lfs.github.com/spec/v1\n",
    )
    return prefix.startswith(signatures) or prefix[32769:32774] == b"CD001"


def matching_media_blobs(entries, hashes):
    # A Git blob can occur in many outgoing commits. Inspect it only once.
    matches = {}
    with subprocess.Popen(["git", "cat-file", "--batch"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as process:
        for oid, name in entries:
            if oid not in matches:
                process.stdin.write(oid + b"\n")
                process.stdin.flush()
                header = process.stdout.readline().split()
                if len(header) != 3 or header[1] != b"blob":
                    raise ValueError("Could not read Git index blob")
                remaining = int(header[2])
                digest = hashlib.sha256()
                prefix = process.stdout.read(min(remaining, 32774))
                if len(prefix) != min(remaining, 32774):
                    raise ValueError("Incomplete Git index blob")
                remaining -= len(prefix)
                digest.update(prefix)
                while remaining:
                    chunk = process.stdout.read(min(remaining, 1024 * 1024))
                    if not chunk:
                        raise ValueError("Incomplete Git index blob")
                    digest.update(chunk)
                    remaining -= len(chunk)
                if process.stdout.read(1) != b"\n":
                    raise ValueError("Invalid Git index blob response")
                matches[oid] = has_media_signature(prefix) or digest.digest() in hashes
            if matches[oid]:
                yield name


def git_tree_entries(revision_range):
    commits = subprocess.check_output(
        ["git", "rev-list", revision_range], text=True).splitlines()
    seen = set()
    for commit in commits:
        tree = subprocess.check_output(["git", "ls-tree", "-r", "-z", commit])
        for entry in tree.split(b"\0"):
            if not entry:
                continue
            metadata, raw_name = entry.split(b"\t", 1)
            mode, kind, oid = metadata.split()
            name = raw_name.decode("utf-8", "surrogateescape")
            item = (mode, oid, name)
            if kind == b"blob" and item not in seen:
                seen.add(item)
                yield item


def local_media_link(oid, name, local_data):
    target = os.fsdecode(subprocess.check_output(["git", "cat-file", "blob", oid]))
    if is_local_media_path(target):
        return True
    resolved = posixpath.normpath(posixpath.join(posixpath.dirname(name), target))
    if is_local_media_path(resolved):
        return True
    if local_data:
        root = pathlib.Path.cwd().resolve()
        destination = pathlib.Path(os.path.abspath(root / resolved))
        # A local directory alias can hide the game data path from the
        # lexical check. Resolve the staged link's target through existing
        # filesystem links as well. Reject loops and inaccessible paths.
        try:
            data_root = local_data.resolve()
            return (destination.is_relative_to(data_root) or
                    destination.resolve().is_relative_to(data_root))
        except (OSError, RuntimeError):
            return True
    return False


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local-data", type=pathlib.Path,
                        help="also compare index blobs with local files by SHA-256")
    parser.add_argument("--range", dest="revision_range",
                        help="also inspect every tree in the outgoing Git revision range")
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
        if mode in (b"100644", b"100755", b"120000"):
            entries.append((mode, oid, raw_name.decode("utf-8", "surrogateescape")))
    if args.revision_range:
        entries.extend(git_tree_entries(args.revision_range))
    rejected = {name for mode, oid, name in entries
                if is_local_media_path(name) or
                (mode == b"120000" and local_media_link(oid, name, args.local_data))}
    hashes = local_file_hashes(args.local_data) if args.local_data else set()
    blobs = [(oid, name) for mode, oid, name in entries if mode != b"120000"]
    rejected.update(matching_media_blobs(blobs, hashes))
    for name in sorted(rejected):
        print(f"Local media must stay outside Git: {name}", file=sys.stderr)
    if rejected:
        return 1
    print("Checked Git entries contain no local media matching the guard rules.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"Media check failed: {error}", file=sys.stderr)
        sys.exit(2)

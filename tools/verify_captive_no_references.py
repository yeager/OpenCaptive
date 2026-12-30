#!/usr/bin/env python3
"""Run the native flow and Continue checks without local reference captures."""

import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data_dir", type=Path)
    parser.add_argument("build_dir", type=Path)
    args = parser.parse_args()
    data_dir = args.data_dir.resolve(strict=True)
    build_dir = args.build_dir.resolve(strict=True)
    if not data_dir.is_dir() or not (build_dir / "opencaptive").is_file():
        parser.error("a data directory and an OpenCaptive build are required")
    root = Path(__file__).resolve().parent.parent
    # Link inputs into a disposable directory. No original files are copied
    # or modified, and the reference-frames directory is deliberately absent.
    with tempfile.TemporaryDirectory(prefix="opencaptive-no-references-") as temporary:
        data = Path(temporary) / "data"
        data.mkdir()
        for entry in data_dir.iterdir():
            if entry.name != "reference-frames":
                (data / entry.name).symlink_to(entry, target_is_directory=entry.is_dir())
        return subprocess.run(
            ["python3", "tools/verify_captive_local_flow.py", str(data), str(build_dir)],
            cwd=root, check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())

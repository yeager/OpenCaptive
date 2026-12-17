#!/usr/bin/env python3
"""Verify native play and transit resume using local media and isolated saves."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data_dir", type=Path)
    parser.add_argument("build_dir", type=Path)
    args = parser.parse_args()
    data = args.data_dir.resolve(strict=True)
    build = args.build_dir.resolve(strict=True)
    executable = build / ("opencaptive.exe" if os.name == "nt" else "opencaptive")
    if not data.is_dir() or not executable.is_file():
        parser.error("a local data directory and a built OpenCaptive are required")

    # Ignore inherited diagnostic settings and isolate every writable profile.
    base_env = {key: value for key, value in os.environ.items()
                if not key.startswith("OPEN_CAPTIVE_")}
    base_env.update(SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    with tempfile.TemporaryDirectory(prefix="opencaptive-local-flow-") as temporary:
        root = Path(temporary)
        for name, checks in (
            ("native flow", (("--captive-flow-check", False),)),
            ("transit restart", (("--captive-flow-check", True),
                                 ("--captive-continue-check", True))),
        ):
            profile = root / ("native" if name == "native flow" else "transit")
            profile.mkdir()
            env = dict(base_env, HOME=str(profile), OPEN_CAPTIVE_SAVE_DIR=str(profile),
                       OPEN_CAPTIVE_ISOLATED_FLOW_CHECK="1")
            for option, transit in checks:
                if transit:
                    env["OPEN_CAPTIVE_TRANSIT_CHECK"] = "1"
                print(f"Checking {name} {option}", flush=True)
                try:
                    result = subprocess.run(
                        [str(executable), "--data", str(data), option], env=env,
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                        text=True, timeout=240, check=False)
                except subprocess.TimeoutExpired:
                    print(f"{name} timed out")
                    return 1
                if result.returncode:
                    print(f"{name} failed with exit status {result.returncode}")
                    print("\n".join(result.stdout.splitlines()[-12:]))
                    return 1
    print("Native flow and transit restart verified; temporary saves removed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

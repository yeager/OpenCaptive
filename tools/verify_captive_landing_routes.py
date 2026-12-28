#!/usr/bin/env python3
"""Compare landing-neighbor movement for native routes against local CAPPO."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path, help="local OpenCaptive data directory")
    parser.add_argument("build", type=Path, help="native build directory")
    parser.add_argument("gm", type=Path, help="local GM.EXE")
    parser.add_argument("cappo", type=Path, help="local CAPPO.EXE")
    parser.add_argument("--all-cells", action="store_true",
                        help="compare every in-bounds map step, not just landing neighbors")
    args = parser.parse_args()
    build = args.build.resolve()
    verifier = Path(__file__).with_name("verify_captive_landing_steps.py")
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
               OPEN_CAPTIVE_LANDING_PARAMETERS="1")
    failed = False
    for route in (1, 43, 60, 68, 88, 108, 124, 128, 136, 140):
        result = subprocess.run(
            [str(build / "opencaptive"), "--data", str(args.data.resolve()),
             "--captive-route-index-check", str(route)],
            env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        words = re.findall(
            r"Landing parameters ax=([0-9a-fA-F]{4}) bx=([0-9a-fA-F]{4}) "
            r"cx=([0-9a-fA-F]{4}) dx=([0-9a-fA-F]{4})", result.stdout)
        # Route diagnostics can subsequently land at another point during
        # recovery. The first handoff belongs to the requested route.
        if not words:
            print(f"Route {route}: no landing handoff", file=sys.stderr)
            failed = True
            continue
        params = [str(int(word, 16)) for word in words[0]]
        check = subprocess.run(
            [sys.executable, str(verifier), str(args.gm.resolve()),
             str(args.cappo.resolve()), str(build / "captive_step_fingerprint"),
             *(["--all-cells"] if args.all_cells else []), *params],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print(f"Route {route}: {check.stdout.strip()}", flush=True)
        if check.returncode:
            failed = True
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())

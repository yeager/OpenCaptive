#!/usr/bin/env python3
"""Compare static movement on isolated routes with local CAPPO and GM code.

The native route checker supplies the handoff parameters at runtime. No game
files, maps, or memory dumps are written.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("gm_exe", type=Path)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("step_helper", type=Path)
    args = parser.parse_args()
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
               OPEN_CAPTIVE_LANDING_PARAMETERS="1")
    env.pop("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR", None)
    verifier = Path(__file__).with_name("verify_captive_landing_steps.py")
    for route in (68, 88, 136, 140):
        run = subprocess.run(
            [str(args.game.resolve()), "--data", str(args.data.resolve()),
             "--captive-route-index-check", str(route)],
            env=env, text=True, capture_output=True, timeout=60, check=False)
        output = run.stdout + "\n" + run.stderr
        match = re.search(
            r"Landing parameters ax=([0-9a-fA-F]+) bx=([0-9a-fA-F]+) "
            r"cx=([0-9a-fA-F]+) dx=([0-9a-fA-F]+)", output)
        if not match or f"Native LAND entered point {route} " not in output:
            print(f"Route {route}: no authenticated native landing", file=sys.stderr)
            return 1
        check = subprocess.run(
            [sys.executable, str(verifier), str(args.gm_exe), str(args.cappo_exe),
             str(args.step_helper.resolve()), "--all-cells", "--setup-connectivity",
             *(str(int(word, 16)) for word in match.groups())],
            text=True, capture_output=True, timeout=120, check=False)
        if check.returncode:
            print(f"Route {route}: local oracle comparison failed", file=sys.stderr)
            return 1
        summary = [line for line in check.stdout.splitlines()
                   if line.startswith(("Map directions", "Static setup connectivity"))]
        if len(summary) != 2:
            print(f"Route {route}: incomplete oracle result", file=sys.stderr)
            return 1
        print(f"Route {route}: " + " | ".join(summary))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, subprocess.TimeoutExpired) as error:
        print(f"Local oracle unavailable ({type(error).__name__})", file=sys.stderr)
        raise SystemExit(2)

#!/usr/bin/env python3
"""Verify native flight and save/resume checkpoints using local media only."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="built opencaptive executable")
    parser.add_argument("data", type=Path, help="local Captive data directory")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="opencaptive-flight-sweep-") as directory:
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
                   OPEN_CAPTIVE_FLIGHT_SWEEP_SAVE_DIR=directory)
        run = subprocess.run([str(args.game.resolve()), "--data", str(args.data.resolve()),
                              "--captive-flight-sweep"], env=env, text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
    match = re.search(r"Native flight sweep passed: (\d+) route visits, (\d+) updates, "
                      r"(\d+) save checkpoints", run.stdout)
    if run.returncode or not match:
        raise SystemExit("Native flight sweep failed or did not report completion")
    visits, updates, checkpoints = map(int, match.groups())
    # Each visit saves phases 1–6 and two points on a complete orbit.
    if visits not in (300, 302) or not updates or checkpoints != visits * 8:
        raise SystemExit("Native flight sweep coverage was incomplete")
    print(f"Verified {visits} route visits, {updates} updates, {checkpoints} save checkpoints.")


if __name__ == "__main__":
    main()

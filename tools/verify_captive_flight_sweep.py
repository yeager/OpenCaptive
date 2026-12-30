#!/usr/bin/env python3
"""Verify native flight and save/resume checkpoints using local media only."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


def isolated_environment(directory):
    """Keep local verification independent of the caller's game profile."""
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("OPEN_CAPTIVE_")}
    env.update(HOME=directory, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
               OPEN_CAPTIVE_SAVE_DIR=directory,
               OPEN_CAPTIVE_FLIGHT_SWEEP_SAVE_DIR=directory)
    return env


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="built opencaptive executable")
    parser.add_argument("data", type=Path, help="local Captive data directory")
    parser.add_argument("--seed", type=int, action="append",
                        help="mission seed to check, 0–65535; repeat for multiple seeds")
    parser.add_argument("--seed-range", type=int, nargs=2, metavar=("FIRST", "LAST"),
                        help="also check every seed in this inclusive range")
    args = parser.parse_args()
    if args.seed and any(not 0 <= seed <= 65535 for seed in args.seed):
        parser.error("seeds must be between 0 and 65535")
    if args.seed_range and not 0 <= args.seed_range[0] <= args.seed_range[1] <= 65535:
        parser.error("seed range must satisfy 0 <= FIRST <= LAST <= 65535")
    seeds = list(args.seed or [])
    if args.seed_range:
        seeds.extend(range(args.seed_range[0], args.seed_range[1] + 1))
    # Preserve the requested order without repeating overlapping ranges.
    for seed in list(dict.fromkeys(seeds)) or [None]:
        with tempfile.TemporaryDirectory(prefix="opencaptive-flight-sweep-") as directory:
            env = isolated_environment(directory)
            command = [str(args.game.resolve()), "--data", str(args.data.resolve()),
                       "--captive-flight-sweep"]
            if seed is not None:
                command.extend(["--captive-audit-seed", str(seed)])
            run = subprocess.run(command, env=env, text=True, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, timeout=300)
        match = re.search(r"Native flight sweep passed: (\d+) route visits, (\d+) updates, "
                          r"(\d+) save checkpoints", run.stdout)
        restored = re.search(r"Native flight presentation restored: (\d+) transit, (\d+) orbit",
                             run.stdout)
        if run.returncode or not match or not restored:
            diagnostics = "\n".join(run.stdout.splitlines()[-12:])
            raise SystemExit(f"Native flight sweep failed or did not complete (seed {seed})\n"
                             f"{diagnostics}")
        visits, updates, checkpoints = map(int, match.groups())
        # Each visit saves phases 1–6 and two points on a complete orbit.
        transit, orbit = map(int, restored.groups())
        if (visits not in (300, 302) or not updates or checkpoints != visits * 8 or
                not 0 < transit <= visits or not 0 < orbit <= visits):
            raise SystemExit(f"Native flight sweep coverage was incomplete (seed {seed})")
        print(f"Seed {seed}: verified {visits} route visits, {updates} updates, "
              f"{checkpoints} save checkpoints, {transit} transit and {orbit} orbit presentations.",
              flush=True)


if __name__ == "__main__":
    main()

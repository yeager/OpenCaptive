#!/usr/bin/env python3
"""Check every Mission 0001 route using the native landing transaction.

Original media is read locally by the game. The report contains only route
indices and outcomes. Exit status is nonzero if a marked route fails.
"""
import argparse
from collections import defaultdict
import os
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", help="path to the native opencaptive executable")
    parser.add_argument("data", help="local game data directory")
    args = parser.parse_args()
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    outcomes = defaultdict(list)
    terrain = []
    for index in range(1, 151):
        try:
            run = subprocess.run(
                [args.game, "--data", args.data, "--captive-route-index-check", str(index)],
                env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                text=True, timeout=30, check=False)
        except (OSError, subprocess.TimeoutExpired) as error:
            print(f"Route {index}: audit could not run ({type(error).__name__})")
            return 2
        for line in run.stdout.splitlines():
            if line.startswith(f"Native point {index} terrain:"):
                terrain.append(line)
        if run.returncode == 0:
            reason = "passed"
        else:
            prefix = f"Native point {index} route audit: "
            reason = next((line[len(prefix):] for line in run.stdout.splitlines()
                           if line.startswith(prefix)), "unclassified failure")
        outcomes[reason].append(index)
    for reason, indices in sorted(outcomes.items()):
        detail = "" if reason == "no landing marker" else " " + ", ".join(map(str, indices))
        print(f"{reason}: {len(indices)}{detail}")
    for line in terrain:
        print(line)
    return int(any(reason not in ("passed", "no landing marker") for reason in outcomes))


if __name__ == "__main__":
    raise SystemExit(main())

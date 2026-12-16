#!/usr/bin/env python3
"""Audit native routes against a local installation. No game files are exported."""

import argparse
import collections
import os
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", help="Path to the built opencaptive executable")
    parser.add_argument("data", help="Local game data directory")
    args = parser.parse_args()
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    results = collections.defaultdict(list)
    for index in range(1, 151):
        try:
            run = subprocess.run(
                [args.executable, "--data", args.data, "--captive-route-index-check", str(index)],
                env=env, capture_output=True, text=True, timeout=30, check=False,
            )
        except (OSError, subprocess.TimeoutExpired) as exc:
            print(f"Route {index}: could not run ({type(exc).__name__})", file=sys.stderr)
            return 2
        reason = next(
            (line.split("route audit:", 1)[1].strip()
             for line in run.stderr.splitlines() if "route audit:" in line),
            "unclassified failure",
        )
        results["passed" if run.returncode == 0 else reason].append(index)
    for reason, indices in sorted(results.items()):
        print(f"{reason}: {len(indices)} ({', '.join(map(str, indices))})")
    return int(any(reason not in ("passed", "no landing marker") for reason in results))


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Check every Mission 0001 route using the native landing transaction.

Original media is read locally by the game. The report contains only route
indices and outcomes. Exit status is nonzero if a marked route fails.
"""
import argparse
from collections import defaultdict
from contextlib import nullcontext
import os
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", help="path to the native opencaptive executable")
    parser.add_argument("data", help="local game data directory")
    parser.add_argument("--check-saves", action="store_true",
                        help="verify save/load in an isolated temporary directory")
    args = parser.parse_args()
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    # Never inherit a caller's save directory for an audit.
    env.pop("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR", None)
    outcomes = defaultdict(list)
    terrain = []
    saves = []
    directory = tempfile.TemporaryDirectory(prefix="opencaptive-route-audit-") if args.check_saves else nullcontext(None)
    with directory as save_dir:
        if save_dir is not None:
            env["OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR"] = save_dir
        for index in range(1, 151):
            try:
                run = subprocess.run(
                    [args.game, "--data", args.data, "--captive-route-index-check", str(index)],
                    env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                    text=True, timeout=30, check=False)
            except (OSError, subprocess.TimeoutExpired) as error:
                print(f"Route {index}: audit could not run ({type(error).__name__})")
                return 2
            lines = run.stdout.splitlines()
            for line in lines:
                if line.startswith(f"Native point {index} terrain:"):
                    terrain.append(line)
            if args.check_saves and f"Native point {index} save/load round trip passed" in lines:
                saves.append(index)
            if run.returncode == 0:
                reason = ("save/load not verified" if args.check_saves and index not in saves
                          else "passed")
            else:
                prefix = f"Native point {index} route audit: "
                reason = next((line[len(prefix):] for line in lines
                               if line.startswith(prefix)), "unclassified failure")
            outcomes[reason].append(index)
    for reason, indices in sorted(outcomes.items()):
        detail = "" if reason == "no landing marker" else " " + ", ".join(map(str, indices))
        print(f"{reason}: {len(indices)}{detail}")
    for line in terrain:
        print(line)
    if args.check_saves:
        print(f"Save/load verified: {len(saves)}" +
              (" " + ", ".join(map(str, saves)) if saves else ""))
    return int(any(reason not in ("passed", "no landing marker") for reason in outcomes))


if __name__ == "__main__":
    raise SystemExit(main())

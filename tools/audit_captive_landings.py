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
    parser.add_argument("--seed", type=int, default=None,
                        help="navigation seed to audit, from 0 to 65535")
    parser.add_argument("--check-saves", action="store_true",
                        help="verify save/load in an isolated temporary directory")
    parser.add_argument("--check-setup", action="store_true",
                        help="require a live walk to each generated setup waypoint")
    parser.add_argument("--check-return", action="store_true",
                        help="also require a live phase-three return walk after setup")
    parser.add_argument("--explain-setup", action="store_true",
                        help="report raw cell-code counts at unreachable setup boundaries")
    args = parser.parse_args()
    if args.seed is not None and not 0 <= args.seed <= 65535:
        parser.error("--seed must be from 0 to 65535")
    if args.explain_setup:
        args.check_setup = True
    if args.check_return:
        args.check_setup = True
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    # Never inherit a caller's save directory for an audit.
    env.pop("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR", None)
    for key in ("OPEN_CAPTIVE_VERIFY_SETUP_WALK", "OPEN_CAPTIVE_VERIFY_LIVE_WALK",
                "OPEN_CAPTIVE_VERIFY_REENTRY_TICKS", "OPEN_CAPTIVE_VERIFY_INTERIOR_TICKS",
                "OPEN_CAPTIVE_VERIFY_RETURN_WALK"):
        env.pop(key, None)
    if args.check_setup:
        env.update(OPEN_CAPTIVE_VERIFY_SETUP_WALK="1", OPEN_CAPTIVE_VERIFY_LIVE_WALK="1")
    if args.check_return:
        env["OPEN_CAPTIVE_VERIFY_RETURN_WALK"] = "1"
    outcomes = defaultdict(list)
    terrain = []
    saves = []
    setup_walks = []
    return_walks = []
    direct_returns = []
    boundary_recoveries = []
    failed_edge_roundtrips = []
    boundaries = []
    directory = tempfile.TemporaryDirectory(prefix="opencaptive-route-audit-") if args.check_saves else nullcontext(None)
    with directory as save_dir:
        if save_dir is not None:
            env["OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR"] = save_dir
        for index in range(1, 151):
            try:
                run = subprocess.run(
                    [args.game, "--data", args.data, "--captive-route-index-check", str(index)] +
                    (["--captive-audit-seed", str(args.seed)] if args.seed is not None else []),
                    env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                    text=True, timeout=30, check=False)
            except (OSError, subprocess.TimeoutExpired) as error:
                print(f"Route {index}: audit could not run ({type(error).__name__})")
                return 2
            lines = run.stdout.splitlines()
            if args.check_setup and any(
                line.startswith(f"Native point {index} live setup walk verified (") for line in lines
            ):
                setup_walks.append(index)
            if args.check_return and any(
                line.startswith("Phase-three live return walk verified (") for line in lines
            ):
                return_walks.append(index)
            if args.check_return and "Phase-three direct edge return verified" in lines:
                direct_returns.append(index)
            if args.check_return and f"Native point {index} boundary recovery: passed" in lines:
                boundary_recoveries.append(index)
            if args.check_return and any(
                line.startswith("Phase-three edge round trip failed (") for line in lines
            ):
                failed_edge_roundtrips.append(index)
            for line in lines:
                if line.startswith(f"Native point {index} terrain:"):
                    terrain.append(line)
                if args.explain_setup and line.startswith(f"Native point {index} setup boundary:"):
                    boundaries.append(line)
            if args.check_saves and f"Native point {index} save/load round trip passed" in lines:
                saves.append(index)
            no_setup_path = args.check_setup and any(
                line.startswith(f"Native point {index} setup walk: no static path")
                for line in lines)
            if args.check_return and f"Native point {index} return walk failed" in lines:
                reason = "phase-three return walk failed"
            elif args.check_setup and any(
                line.startswith("Native live walk stopped at (") and line.endswith("result 1")
                for line in lines):
                reason = "live setup stopped at pending event"
            elif no_setup_path and (run.returncode == 0 or
                f"Native point {index} route audit: static setup walk failed" in lines):
                reason = "setup waypoint unreachable"
            elif run.returncode == 0:
                reason = ("save/load not verified" if args.check_saves and index not in saves
                          else "passed")
                if args.check_setup:
                    if index not in setup_walks and f"Native point {index} setup walk: not applicable" not in lines:
                        reason = "live setup walk not verified"
                if args.check_return and reason == "passed" and index in setup_walks:
                    if index not in return_walks and index not in direct_returns:
                        reason = "live return not verified"
                    elif index not in boundary_recoveries:
                        reason = "boundary recovery not verified"
            else:
                prefix = f"Native point {index} route audit: "
                reason = next((line[len(prefix):] for line in lines
                               if line.startswith(prefix)), "unclassified failure")
            outcomes[reason].append(index)
    if args.seed is not None:
        print(f"Navigation seed: {args.seed}")
    for reason, indices in sorted(outcomes.items()):
        detail = "" if reason == "no landing marker" else " " + ", ".join(map(str, indices))
        print(f"{reason}: {len(indices)}{detail}")
    for line in terrain:
        print(line)
    for line in boundaries:
        print(line)
    if args.check_saves:
        print(f"Save/load verified: {len(saves)}" +
              (" " + ", ".join(map(str, saves)) if saves else ""))
    if args.check_setup:
        print(f"Live setup walks verified: {len(setup_walks)}" +
              (" " + ", ".join(map(str, setup_walks)) if setup_walks else ""))
    if args.check_return:
        print(f"Live return walks verified: {len(return_walks)}" +
              (" " + ", ".join(map(str, return_walks)) if return_walks else ""))
        print(f"Direct edge returns verified: {len(direct_returns)}" +
              (" " + ", ".join(map(str, direct_returns)) if direct_returns else ""))
        print(f"Boundary recoveries verified: {len(boundary_recoveries)}" +
              (" " + ", ".join(map(str, boundary_recoveries)) if boundary_recoveries else ""))
        print(f"Failed edge round trips: {len(failed_edge_roundtrips)}" +
              (" " + ", ".join(map(str, failed_edge_roundtrips)) if failed_edge_roundtrips else ""))
    return int(any(reason not in ("passed", "no landing marker") for reason in outcomes))


if __name__ == "__main__":
    raise SystemExit(main())

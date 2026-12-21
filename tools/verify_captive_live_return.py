#!/usr/bin/env python3
"""Compare a failed live return checkpoint with the local CAPPO movement helper.

Checkpoint data stays in memory between local processes. Only counts are shown.
The comparison uses live step records and excludes subsequent world ticks.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("game", "data", "gm_exe", "cappo_exe", "step_helper"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--route", type=int, required=True)
    parser.add_argument("--seed", type=int, default=7)
    parser.add_argument("--require-return-reachable", action="store_true",
                        help="fail when the captured static graph cannot reach the edge")
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--checkpoint", type=int, default=1,
                        help="failed checkpoint number, starting at 1")
    selection.add_argument("--return-stop", action="store_true",
                        help="compare the final walked return state on failure")
    args = parser.parse_args()
    if not 1 <= args.route <= 150 or not 0 <= args.seed <= 65535 or args.checkpoint < 1:
        parser.error("route must be 1..150, seed 0..65535 and checkpoint positive")
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
               OPEN_CAPTIVE_VERIFY_SETUP_WALK="1", OPEN_CAPTIVE_VERIFY_LIVE_WALK="1",
               OPEN_CAPTIVE_VERIFY_INTERIOR_WALK="1", OPEN_CAPTIVE_VERIFY_RETURN_WALK="1",
               OPEN_CAPTIVE_VERIFY_PLACEMENT_RECOVERY="1",
               OPEN_CAPTIVE_RETURN_WAIT_TICKS="4096", OPEN_CAPTIVE_ORACLE_LIVE_MAP="1")
    env.pop("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR", None)
    if args.return_stop:
        env["OPEN_CAPTIVE_ORACLE_RETURN_STOP"] = "1"
    run = subprocess.run([str(args.game.resolve()), "--data", str(args.data.resolve()),
                          "--captive-route-index-check", str(args.route),
                          "--captive-audit-seed", str(args.seed)], env=env,
                         capture_output=True, timeout=180, check=False)
    stream = run.stderr
    if args.return_stop:
        occupancy = re.findall(rb"^CAPTIVE_RETURN_OCCUPANCY marked=(\d+) generated_marker=(\d+) "
                               rb"actors=(\d+) groups=(\d+)$", stream, re.MULTILINE)
        if occupancy:
            marked, generated, actors, groups = map(int, occupancy[-1])
            print(f"Return target occupancy: marked={marked}, generated marker={generated}, "
                  f"actors={actors}, scheduled groups={groups}")
        _, separator, stream = stream.rpartition(b"CAPTIVE_RETURN_STOP_BEGIN\n")
        if not separator:
            print("No failed return walk captured.", file=sys.stderr)
            return 2
    matches = list(re.finditer(rb"^CAPTIVE_LIVE_ORACLE (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) "
                               rb"([0-9a-f]{4096}) ([0-9a-f]{64}) ([01]{8192})$",
                               stream, re.MULTILINE))
    if args.checkpoint > len(matches):
        print("No failed live checkpoint captured.", file=sys.stderr)
        return 2
    match = matches[-1] if args.return_stop else matches[args.checkpoint - 1]
    ax, bx, cx, dx, x, y = (v.decode() for v in match.groups()[:6])
    payload = (bytes.fromhex(match.group(7).decode()) +
               bytes.fromhex(match.group(8).decode()) + match.group(9))
    verifier = Path(__file__).with_name("verify_captive_landing_steps.py")
    check = subprocess.run([sys.executable, str(verifier), str(args.gm_exe),
                            str(args.cappo_exe), str(args.step_helper), "--all-cells",
                            "--live-interior", "--live-map-stdin", "--return-connectivity",
                            "--return-start", x, y,
                            *(["--require-return-reachable"] if args.require_return_reachable else []),
                            ax, bx, cx, dx], input=payload,
                           capture_output=True, timeout=180, check=False)
    for line in check.stdout.decode(errors="replace").splitlines():
        if line.startswith(("Map directions", "Static return connectivity",
                            "Live reachable cells", "Minimum blocked return steps")):
            print(line)
    if not check.stdout or check.returncode:
        print("Local movement comparison did not match or could not finish.", file=sys.stderr)
    return check.returncode


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, subprocess.TimeoutExpired, ValueError):
        print("Local checkpoint comparison unavailable.", file=sys.stderr)
        raise SystemExit(2)

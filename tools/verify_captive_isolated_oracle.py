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


def entry_position(output):
    matches = re.findall(r"^Original entry position=(\d+),(\d+)$", output, re.MULTILINE)
    if len(matches) != 1:
        raise ValueError("missing or ambiguous original entry position")
    x, y = map(int, matches[0])
    if not (0 <= x < 64 and 0 <= y < 32):
        raise ValueError("original entry position outside map")
    return x, y


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("gm_exe", type=Path)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("step_helper", type=Path)
    parser.add_argument("--live-boundary", action="store_true",
                        help="compare phase-three maps and entry steps for isolated routes")
    parser.add_argument("--return-connectivity", action="store_true",
                        help="also compare static landing-to-return connectivity")
    parser.add_argument("--route", type=int, action="append",
                        help="select a route, repeat as needed")
    parser.add_argument("--seed", type=int, default=0)
    args = parser.parse_args()
    if args.return_connectivity and not args.live_boundary:
        parser.error("--return-connectivity requires --live-boundary")
    if not 0 <= args.seed <= 65535 or (args.route and any(
            not 1 <= route <= 150 for route in args.route)):
        parser.error("seed must be 0..65535 and routes must be 1..150")
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
               OPEN_CAPTIVE_LANDING_PARAMETERS="1")
    env.pop("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR", None)
    verifier = Path(__file__).with_name("verify_captive_landing_steps.py")
    for route in args.route or (68, 88, 136, 140):
        run = subprocess.run(
            [str(args.game.resolve()), "--data", str(args.data.resolve()),
             "--captive-route-index-check", str(route), "--captive-audit-seed", str(args.seed)],
            env=env, text=True, capture_output=True, timeout=60, check=False)
        output = run.stdout + "\n" + run.stderr
        match = re.search(
            r"Landing parameters ax=([0-9a-fA-F]+) bx=([0-9a-fA-F]+) "
            r"cx=([0-9a-fA-F]+) dx=([0-9a-fA-F]+)", output)
        if not match or f"Native LAND entered point {route} " not in output:
            print(f"Route {route}: no authenticated native landing", file=sys.stderr)
            return 1
        params = [str(int(word, 16)) for word in match.groups()]
        return_start = []
        if args.return_connectivity:
            # The selector-zero GM image has no landing position. Obtain the
            # actual CAPPO position after the selector-two landing/setup chain.
            setup = subprocess.run(
                [sys.executable, str(verifier.with_name("verify_captive_setup_execution.py")),
                 str(args.gm_exe), str(args.cappo_exe), str(args.step_helper.resolve()),
                 "--landing-chain", "--check-entry-steps", "--report-entry-position", "--",
                 params[0], params[1], params[3]],
                text=True, capture_output=True, timeout=120, check=False)
            if setup.returncode:
                print(f"Route {route}: original entry comparison failed", file=sys.stderr)
                return 1
            try:
                x, y = entry_position(setup.stdout)
            except ValueError:
                print(f"Route {route}: original entry position unavailable", file=sys.stderr)
                return 1
            return_start = ["--return-start", str(x), str(y)]
        if args.live_boundary:
            params[2] = "0"
        check = subprocess.run(
            [sys.executable, str(verifier), str(args.gm_exe), str(args.cappo_exe),
             str(args.step_helper.resolve()), "--all-cells",
             "--live-interior" if args.live_boundary else "--setup-connectivity",
             *(["--return-connectivity", *return_start] if args.return_connectivity else []), *params],
            text=True, capture_output=True, timeout=120, check=False)
        if check.returncode:
            print(f"Route {route}: local oracle comparison failed", file=sys.stderr)
            return 1
        summary = [line for line in check.stdout.splitlines()
                   if line.startswith(("Map directions", "Static setup connectivity"))]
        if len(summary) != (1 if args.live_boundary else 2):
            print(f"Route {route}: incomplete oracle result", file=sys.stderr)
            return 1
        print(f"Route {route}: " + " | ".join(summary))
        if args.return_connectivity:
            for line in check.stdout.splitlines():
                if line.startswith(("Static return connectivity", "original minimum blocked return",
                                    "native minimum blocked return")):
                    print("  " + line)
        if args.live_boundary:
            boundary = subprocess.run(
                [sys.executable, str(verifier.with_name("verify_captive_boundary_steps.py")),
                 str(args.gm_exe), str(args.cappo_exe), str(args.step_helper.resolve()), *params],
                text=True, capture_output=True, timeout=120, check=False)
            if boundary.returncode:
                print(f"Route {route}: boundary comparison failed", file=sys.stderr)
                return 1
            print("  " + " | ".join(boundary.stdout.strip().splitlines()))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, subprocess.TimeoutExpired) as error:
        print(f"Local oracle unavailable ({type(error).__name__})", file=sys.stderr)
        raise SystemExit(2)

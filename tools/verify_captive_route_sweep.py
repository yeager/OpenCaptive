#!/usr/bin/env python3
"""Audit native routes against locally installed Captive data.

Each route gets an isolated temporary save profile. No game files are copied.
"""
import argparse
import concurrent.futures
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("--seeds", type=int, nargs="+", default=[0, 2, 7])
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if any(not 0 <= seed <= 65535 for seed in args.seeds) or args.jobs < 1:
        parser.error("seeds must be 0..65535 and jobs must be positive")
    executable, data = args.executable.resolve(), args.data.resolve()
    base = {k: v for k, v in os.environ.items() if not k.startswith("OPEN_CAPTIVE_")}

    def audit(pair):
        seed, route = pair
        with tempfile.TemporaryDirectory(prefix="oc-route-sweep-") as profile:
            env = dict(base, HOME=profile, OPEN_CAPTIVE_SAVE_DIR=profile,
                       OPEN_CAPTIVE_CACHE_HOME=profile,
                       OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR=profile,
                       OPEN_CAPTIVE_VERIFY_SETUP_WALK="1",
                       OPEN_CAPTIVE_VERIFY_LIVE_WALK="1",
                       OPEN_CAPTIVE_VERIFY_INTERIOR_WALK="1",
                       OPEN_CAPTIVE_VERIFY_RETURN_WALK="1",
                       OPEN_CAPTIVE_VERIFY_PLACEMENT_RECOVERY="1",
                       OPEN_CAPTIVE_RETURN_WAIT_TICKS="4096")
            try:
                result = subprocess.run(
                    [str(executable), "--data", str(data), "--captive-route-index-check",
                     str(route), "--captive-audit-seed", str(seed)],
                    cwd=profile, env=env, stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT, text=True, timeout=args.timeout)
            except subprocess.TimeoutExpired:
                return pair, "timeout", ""
            empty = f"Native point {route} has no surface; landing rejection verified"
            landed = f"Native point {route} route check passed"
            if result.returncode or not (empty in result.stdout or landed in result.stdout):
                return pair, "failed", result.stdout[-3000:]
            return pair, "empty" if empty in result.stdout else "landed", ""

    pairs = [(seed, route) for seed in args.seeds for route in range(1, 151)]
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = list(pool.map(audit, pairs))
    for (seed, route), status, output in results:
        if status in ("failed", "timeout"):
            print(f"Seed {seed}, route {route}: {status}\n{output}")
    counts = {status: sum(r[1] == status for r in results)
              for status in ("landed", "empty", "failed", "timeout")}
    print("Route sweep:", counts)
    return int(bool(counts["failed"] or counts["timeout"]))


if __name__ == "__main__":
    raise SystemExit(main())

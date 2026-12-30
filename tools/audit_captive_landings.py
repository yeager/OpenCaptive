#!/usr/bin/env python3
"""Check every Mission 0001 route using the native landing transaction.

Original media is read locally by the game. The report contains only route
indices and outcomes. Exit status is nonzero if a marked route fails.
"""
import argparse
import hashlib
import json
from collections import Counter, defaultdict
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", help="path to the native opencaptive executable")
    parser.add_argument("data", help="local game data directory")
    parser.add_argument("--seed", type=int, action="append",
                        help="navigation seed to audit, from 0 to 65535; repeat for multiple seeds")
    parser.add_argument("--seed-range", type=int, nargs=2, metavar=("FIRST", "LAST"),
                        help="include every navigation seed in this inclusive range")
    parser.add_argument("--route", type=int, action="append",
                        help="route to audit, from 1 to 150; repeat to select multiple routes")
    parser.add_argument("--require-landing", action="store_true",
                        help="fail when a selected route has no landing marker")
    parser.add_argument("--json", action="store_true",
                        help="emit a JSON summary instead of the text report")
    parser.add_argument("--summary", action="store_true",
                        help="show aggregate counts and unresolved routes across seeds")
    parser.add_argument("--jobs", type=int, default=1,
                        help="number of seeds to audit concurrently")
    parser.add_argument("--route-timeout", type=int, default=30,
                        help="minimum seconds allowed per route, from 1 to 3600")
    parser.add_argument("--checkpoint", type=Path,
                        help="resume completed seeds from a local checkpoint file")
    parser.add_argument("--check-saves", action="store_true",
                        help="verify save/load in an isolated temporary directory")
    parser.add_argument("--check-every-step", action="store_true",
                        help="verify saves after each setup step, iris input and requested interior or return step")
    parser.add_argument("--check-setup", action="store_true",
                        help="require a live walk to each generated setup waypoint")
    parser.add_argument("--check-orbit-recovery", action="store_true",
                        help="verify explicit pause-to-orbit and resume preserve the landed dungeon")
    parser.add_argument("--check-interior", action="store_true",
                        help="require a sustained live walk through the generated landing map")
    parser.add_argument("--sealed-wait-ticks", type=int, default=4096,
                        help="maximum native ticks to wait for a sealed entry, 1 to 65536")
    parser.add_argument("--return-wait-ticks", type=int, default=256,
                        help="maximum native ticks per blocked return wait, 1 to 65536")
    parser.add_argument("--check-return", action="store_true",
                        help="also require a live phase-three return walk after setup")
    parser.add_argument("--check-placement-recovery", action="store_true",
                        help="try verified recovery steps during interior and return walks")
    parser.add_argument("--check-reentry", action="store_true",
                        help="require GM reentry from the walked edge without changing the clock")
    parser.add_argument("--check-natural-reentry", action="store_true",
                        help="try a real adjacent map transition during the return walk and require its live clock")
    parser.add_argument("--check-automatic-edge", action="store_true",
                        help="require the walked edge to pass the automatic dispatcher without a key press")
    parser.add_argument("--explain-setup", action="store_true",
                        help="report raw cell-code counts at unreachable setup boundaries")
    parser.add_argument("--compare-static-original", nargs=3, type=Path,
                        metavar=("GM_EXE", "CAPPO_EXE", "STEP_HELPER"),
                        help="compare static setup graphs using local originals and captive_step_fingerprint")
    parser.add_argument("--compare-handoff-original", nargs=3, type=Path,
                        metavar=("GM_EXE", "CAPPO_EXE", "STEP_HELPER"),
                        help="compare reached setup handoffs and entry steps with local CAPPO and GM execution")
    args = parser.parse_args()
    if args.json and args.summary:
        parser.error("--json and --summary cannot be used together")
    if args.seed and any(not 0 <= seed <= 65535 for seed in args.seed):
        parser.error("--seed must be from 0 to 65535")
    if args.seed_range and not 0 <= args.seed_range[0] <= args.seed_range[1] <= 65535:
        parser.error("--seed-range must satisfy 0 <= FIRST <= LAST <= 65535")
    if args.route and any(not 1 <= route <= 150 for route in args.route):
        parser.error("--route must be from 1 to 150")
    args.route = sorted(set(args.route)) if args.route else range(1, 151)
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    if not 1 <= args.route_timeout <= 3600:
        parser.error("--route-timeout must be from 1 to 3600 seconds")
    if not 1 <= args.sealed_wait_ticks <= 65536:
        parser.error("--sealed-wait-ticks must be from 1 to 65536")
    if not 1 <= args.return_wait_ticks <= 65536:
        parser.error("--return-wait-ticks must be from 1 to 65536")
    if args.explain_setup or args.check_interior or args.check_orbit_recovery:
        args.check_setup = True
    if args.check_every_step:
        args.check_setup = True
        args.check_saves = True
    if args.check_placement_recovery:
        args.check_interior = True
        args.check_return = True
    if args.check_automatic_edge:
        args.check_return = True
    if args.check_natural_reentry:
        args.check_reentry = True
        args.check_interior = True
        args.check_placement_recovery = True
        args.check_automatic_edge = True
    if args.check_reentry:
        args.check_return = True
    if args.check_return:
        args.check_setup = True
    if args.compare_static_original or args.compare_handoff_original:
        args.check_setup = True
    seeds = list(args.seed or [])
    if args.seed_range:
        first, last = args.seed_range
        seeds.extend(range(first, last + 1))
    seeds = list(dict.fromkeys(seeds)) or [None]
    checkpoint = None
    completed = {}
    if args.checkpoint:
        try:
            fingerprint = audit_fingerprint(args)
            checkpoint = {"version": 1, "fingerprint": fingerprint, "results": {}}
            if args.checkpoint.exists():
                checkpoint = json.loads(args.checkpoint.read_text())
                if not isinstance(checkpoint, dict) or checkpoint.get("version") != 1 or checkpoint.get("fingerprint") != fingerprint:
                    raise ValueError("checkpoint does not match the game, data or audit options")
                if not isinstance(checkpoint.get("results"), dict):
                    raise ValueError("invalid checkpoint results")
                for key, result in checkpoint["results"].items():
                    if (not isinstance(result, list) or len(result) != 3 or
                            result[0] not in (0, 1) or not isinstance(result[1], list) or
                            not isinstance(result[2], dict) or str(result[2].get("seed")) != key or
                            result[2].get("status") != result[0]):
                        raise ValueError("invalid checkpoint result")
            completed = checkpoint["results"]
        except (OSError, ValueError, TypeError) as error:
            parser.error(f"cannot open checkpoint: {error}")
    # Saves remain isolated per seed. The immutable asset cache can be shared
    # across workers and is removed after every worker has finished.
    with tempfile.TemporaryDirectory(prefix="opencaptive-audit-cache-") as cache_home:
        args.cache_home = cache_home
        args.cancel = threading.Event()
        results_by_seed = {}
        pending = []
        for seed in seeds:
            key = str(seed)
            if key in completed:
                results_by_seed[seed] = completed[key]
            else:
                pending.append(seed)

        def accept(seed, result):
            results_by_seed[seed] = result
            # Timeouts and execution errors are retried on the next run.
            if checkpoint is not None and result[0] != 2:
                completed[str(seed)] = result
                write_audit_checkpoint(args.checkpoint, checkpoint)

        try:
            if args.jobs == 1 or len(pending) <= 1:
                for seed in pending:
                    accept(seed, audit_seed(args, seed))
            else:
                with ThreadPoolExecutor(max_workers=min(args.jobs, len(pending))) as pool:
                    remaining = iter(pending)
                    futures = {}
                    def submit_next():
                        try:
                            seed = next(remaining)
                        except StopIteration:
                            return
                        futures[pool.submit(audit_seed, args, seed)] = seed
                    for _ in range(min(args.jobs, len(pending))):
                        submit_next()
                    try:
                        while futures:
                            ready, _ = wait(futures, return_when=FIRST_COMPLETED)
                            for future in ready:
                                seed = futures.pop(future)
                                accept(seed, future.result())
                                submit_next()
                    except BaseException:
                        args.cancel.set()
                        for future in futures:
                            future.cancel()
                        raise
        except OSError as error:
            parser.error(f"cannot write checkpoint: {error}")
        results = [results_by_seed[seed] for seed in seeds]
    if args.json:
        print(json.dumps({"seeds": [summary for _, _, summary in results]}, sort_keys=True))
    elif args.summary:
        print(aggregate_report([summary for _, _, summary in results]))
    else:
        for _, report, _ in results:
            print("\n".join(report))
    return max(status for status, _, _ in results)


def audit_fingerprint(args):
    """Bind cached results to the executable, local inputs and audit settings."""
    digest = hashlib.sha256()

    def add_file(path):
        file_digest = hashlib.sha256()
        with Path(path).open("rb") as stream:
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                file_digest.update(chunk)
        digest.update(file_digest.digest())

    data = Path(args.data).resolve()
    if not data.is_dir():
        raise ValueError("local data directory not found")
    if args.checkpoint.resolve().is_relative_to(data):
        raise ValueError("checkpoint must be outside the local data directory")
    add_file(args.game)
    add_file(__file__)
    def fail(error):
        raise error

    for root, dirs, files in os.walk(data, onerror=fail):
        dirs.sort()
        files.sort()
        for name in dirs:
            if Path(root, name).is_symlink():
                raise ValueError("checkpointing does not support symlinked data directories")
        for name in files:
            path = Path(root, name)
            if path.is_symlink() or not path.is_file():
                raise ValueError("local data contains a non-file entry")
            relative = os.fsencode(path.relative_to(data))
            digest.update(len(relative).to_bytes(8, "little"))
            digest.update(relative)
            add_file(path)
    settings = {key: value for key, value in vars(args).items()
                if key.startswith("check_") or key == "explain_setup"}
    settings["routes"] = list(args.route)
    settings["sealed_wait_ticks"] = args.sealed_wait_ticks
    settings["return_wait_ticks"] = args.return_wait_ticks
    settings["route_timeout"] = args.route_timeout
    for paths in (args.compare_static_original, args.compare_handoff_original):
        if paths:
            for path in paths:
                add_file(path)
    if args.compare_static_original:
        settings["compare_static_original"] = True
    if args.compare_handoff_original:
        settings["compare_handoff_original"] = True
    digest.update(json.dumps(settings, sort_keys=True).encode())
    return digest.hexdigest()


def write_audit_checkpoint(path, checkpoint):
    """Replace the local checkpoint only after the new JSON is complete."""
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent,
                                         prefix=".audit-", delete=False) as stream:
            temporary = Path(stream.name)
            json.dump(checkpoint, stream, sort_keys=True)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def aggregate_report(summaries):
    """Summarize route outcomes without including diagnostic game output."""
    counts = Counter()
    checks = Counter()
    reentry_phases = Counter()
    failures = []
    comparisons = []
    for summary in summaries:
        reentry_phases.update(summary.get("walked_return_clock_phases", {}).values())
        for wait in summary.get("sealed_waits", {}).values():
            checks["sealed_wait_opened" if wait["moved"] else "sealed_wait_without_step"] += 1
        if "error" in summary:
            failures.append(f"seed {summary.get('seed')}: {summary['error']}")
        for reason, routes in summary.get("outcomes", {}).items():
            counts[reason] += len(routes)
            if reason not in ("passed", "no landing marker"):
                failures.append(f"seed {summary.get('seed')}: {reason} "
                                + ", ".join(map(str, routes)))
        for key in ("save_load", "flight_checkpoints", "live_setup", "walking_checkpoints", "step_save_checks", "live_interior", "live_return", "retained_orbit_recoveries", "walked_orbit_recoveries", "edge_orbit_recoveries",
                    "interior_step_save_checks", "return_step_save_checks",
                    "direct_return", "sealed_edge_recovery", "boundary_recovery", "failed_edge_roundtrips",
                    "reentry_checkpoints", "simulated_reentry_clocks", "continuous_setup_interior",
                    "continuous_reentry", "setup_placement_recoveries"):
            if key in summary:
                checks[key] += len(summary[key])
        for route, result in summary.get("static_comparisons", {}).items():
            comparisons.append(f"seed {summary.get('seed')}, route {route}: {result}")
    lines = [f"Seeds: {len(summaries)}",
             f"Routes checked: {sum(s.get('routes_checked', 0) for s in summaries)}"]
    lines.extend(f"{reason}: {count}" for reason, count in sorted(counts.items()))
    lines.extend(f"{key}: {count}" for key, count in sorted(checks.items()))
    lines.extend(f"walked return clock phase {phase}: {count}"
                 for phase, count in sorted(reentry_phases.items()))
    lines.extend(comparisons)
    lines.extend(failures)
    return "\n".join(lines)


def parse_walk_diagnostics(lines):
    """Summarize live walk failures without retaining map bytes or records."""
    detail = {}
    for line in lines:
        match = re.fullmatch(
            r"Native point (\d+) automatic edge failure: stage=([a-z_]+) "
            r"initial_phase=(\d+) counter=(\d+) final_phase=(\d+) dirty=(\d+) ticks=(\d+)", line)
        if match:
            detail.setdefault("automatic_edge_failures", []).append({
                "stage": match[2], "initial_phase": int(match[3]), "counter": int(match[4]),
                "final_phase": int(match[5]), "dirty": int(match[6]), "ticks": int(match[7]),
            })
        match = re.fullmatch(
            r"Native point (\d+) carving detour candidates=(\d+) reachable=(\d+) "
            r"walked=(\d+) initialized=(\d+) started=(\d+) finished=(\d+)", line)
        if match:
            detail.setdefault("carving_detours", []).append(dict(zip(
                ("candidates", "reachable", "walked", "initialized", "started", "finished"),
                map(int, match.groups()[1:]))))
        match = re.fullmatch(
            r"Native point (\d+) natural return clock: phase=(\d+) waited=(\d+)", line)
        if match:
            detail.setdefault("natural_return_clocks", []).append({
                "phase": int(match[2]), "waited": int(match[3]),
            })
        match = re.fullmatch(
            r"Native interior walk has no suitable waypoint from \((\d+),(\d+)\), "
            r"max distance=(\d+) power=([01])", line)
        if match:
            detail["interior_start"] = {
                "position": [int(match[1]), int(match[2])],
                "max_distance": int(match[3]), "powered": bool(int(match[4])),
            }
        match = re.fullmatch(
            r"Native interior neighbor: direction=(\d+) code=\d+ flags=\d+ "
            r"type=\d+ movable=([01]) occupied=([01])", line)
        if match and "interior_start" in detail:
            detail["interior_start"].setdefault("neighbors", {})[match[1]] = {
                "movable": bool(int(match[2])), "occupied": bool(int(match[3])),
            }
        match = re.fullmatch(
            r"Native point (\d+) initial interior waited (\d+) ticks, available=([01])", line)
        if match:
            detail["initial_wait"] = {"ticks": int(match[2]), "available": bool(int(match[3]))}
        match = re.fullmatch(
            r"Native point (\d+) sealed turn wait: turns=(\d+) ticks=(\d+) available=([01])", line)
        if match:
            detail.setdefault("sealed_turn_waits", []).append({
                "turns": int(match[2]), "ticks": int(match[3]), "available": bool(int(match[4])),
            })
        match = re.fullmatch(
            r"Native interior walk stopped at \((\d+),(\d+)\), goal=\((\d+),(\d+)\), "
            r"steps=(\d+) attempts=(\d+)", line)
        if match:
            detail["interior_stop"] = {
                "position": [int(match[1]), int(match[2])],
                "goal": [int(match[3]), int(match[4])],
                "steps": int(match[5]), "attempts": int(match[6]),
            }
        match = re.fullmatch(
            r"Phase-three return check failed at \((\d+),(\d+)\), goal=(\d+), "
            r"steps=(\d+), remaining=(\d+)", line)
        if match:
            detail["return_stop"] = {
                "position": [int(match[1]), int(match[2])],
                "goal": [int(match[3]), 0], "steps": int(match[4]),
                "remaining": int(match[5]),
            }
        match = re.fullmatch(
            r"Native point (\d+) (initial return path|return path) waited (\d+) ticks, available=([01])", line)
        if match:
            detail.setdefault("return_waits", []).append({
                "stage": match[2], "ticks": int(match[3]), "available": bool(int(match[4])),
            })
        match = re.match(
            r"Native step did not reach \((\d+),(\d+)\): actual=\((\d+),(\d+)\) "
            r"facing=(\d+) mode=\d+ cooldown=\d+ movable=([01]) occupied=([01]) power=([01])\b", line)
        if match:
            detail["last_blocked_step"] = {
                "target": [int(match[1]), int(match[2])],
                "position": [int(match[3]), int(match[4])], "facing": int(match[5]),
                "movable": bool(int(match[6])), "occupied": bool(int(match[7])),
                "powered": bool(int(match[8])),
            }
            markers = re.search(r"\borigin=\d+/(\d+) target=\d+/(\d+)\b", line)
            if markers:
                # Retain collision markers only, never raw map bytes.
                detail["last_blocked_step"]["origin_marked"] = bool(int(markers[1]) & 0x80)
                detail["last_blocked_step"]["target_marked"] = bool(int(markers[2]) & 0x80)
        match = re.fullmatch(r"Phase-three edge round trip failed \(phase=(\d+), dirty=(\d+)\)", line)
        if match:
            detail["return_edge"] = {"phase": int(match[1]), "dirty": int(match[2])}
    return detail


def audit_seed(args, seed):
    report = []
    def emit(line):
        report.append(line)

    # Diagnostic flags and profile paths must come only from this audit.
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("OPEN_CAPTIVE_")}
    env.update(SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    if args.check_setup:
        env.update(OPEN_CAPTIVE_VERIFY_SETUP_WALK="1", OPEN_CAPTIVE_VERIFY_LIVE_WALK="1")
    if args.check_orbit_recovery:
        env["OPEN_CAPTIVE_VERIFY_ORBIT_RECOVERY"] = "1"
    if args.check_every_step:
        env["OPEN_CAPTIVE_VERIFY_EVERY_STEP_SAVE"] = "1"
    if args.explain_setup:
        env["OPEN_CAPTIVE_TRACE_SETUP_WAIT"] = "1"
    if args.check_placement_recovery:
        env["OPEN_CAPTIVE_VERIFY_PLACEMENT_RECOVERY"] = "1"
    if args.compare_static_original or args.compare_handoff_original:
        env["OPEN_CAPTIVE_LANDING_PARAMETERS"] = "1"
    if args.check_return:
        env["OPEN_CAPTIVE_VERIFY_RETURN_WALK"] = "1"
        env["OPEN_CAPTIVE_RETURN_WAIT_TICKS"] = str(args.return_wait_ticks)
    if args.check_natural_reentry:
        env["OPEN_CAPTIVE_VERIFY_NATURAL_REENTRY"] = "1"
    if args.check_interior:
        env["OPEN_CAPTIVE_VERIFY_INTERIOR_WALK"] = "1"
        env["OPEN_CAPTIVE_SEALED_WAIT_TICKS"] = str(args.sealed_wait_ticks)
    outcomes = defaultdict(list)
    terrain = []
    saves = []
    flight_checkpoints = []
    iris_animation_checkpoints = []
    iris_occupied_checkpoints = []
    walked_orbit_recoveries = []
    edge_orbit_recoveries = []
    orbit_recoveries = []
    setup_walks = []
    setup_recoveries = []
    verified_handoffs = []
    walking_checkpoints = []
    step_save_checks = []
    interior_step_save_checks = []
    return_step_save_checks = []
    interior_walks = []
    return_walks = []
    direct_returns = []
    sealed_edge_recoveries = []
    sealed_waits = {}
    sealed_pause_recoveries = {}
    sealed_wait_save_checks = []
    sealed_interior_save_checks = []
    loaded_sealed_exits = []
    boundary_recoveries = []
    reentry_checkpoints = []
    natural_reentries = []
    simulated_reentry_clocks = []
    automatic_edges = {}
    walked_return_clock_phases = {}
    failed_edge_roundtrips = []
    boundaries = []
    placement_reasons = {}
    placement_contexts = {}
    live_placement_snapshots = {}
    placement_selections = {}
    marker_retry_directions = {}
    interior_recoveries = {}
    return_recoveries = {}
    interior_adjustments = {}
    return_adjustments = {}
    placement_recovery_controls = {}
    actor_waits = {}
    occupied_goals = {}
    setup_waits = {}
    static_comparisons = {}
    handoff_comparisons = {}
    occupied_entry_comparisons = {}
    walk_diagnostics = {}
    timed_out = False
    with tempfile.TemporaryDirectory(prefix="opencaptive-route-audit-") as save_dir:
        env["HOME"] = save_dir
        if getattr(args, "cache_home", None):
            env["OPEN_CAPTIVE_CACHE_HOME"] = args.cache_home
        env["OPEN_CAPTIVE_SAVE_DIR"] = save_dir
        # Live setup verifies the interior checkpoint as well as the handoff.
        if args.check_saves or args.check_setup:
            env["OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR"] = save_dir
        for index in args.route:
            if getattr(args, "cancel", None) and args.cancel.is_set():
                return 2, report, {"seed": seed, "status": 2, "error": "audit cancelled"}
            route_env = env.copy()
            if args.check_saves:
                route_env["OPEN_CAPTIVE_FLIGHT_CHECKPOINT_ROUTE"] = str(index)
            try:
                run = subprocess.run(
                    [args.game, "--data", args.data, "--captive-route-index-check", str(index)] +
                    (["--captive-audit-seed", str(seed)] if seed is not None else []),
                    env=route_env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                    text=True, timeout=max(args.route_timeout, args.sealed_wait_ticks // 512,
                                           args.return_wait_ticks // 128), check=False)
            except subprocess.TimeoutExpired:
                # One slow route must not hide results for the remaining map.
                outcomes["audit timed out"].append(index)
                timed_out = True
                continue
            except OSError as error:
                emit(f"Route {index}: audit could not run ({type(error).__name__})")
                return 2, report, {"seed": seed, "status": 2, "error": "audit could not run"}
            lines = run.stdout.splitlines()
            if (args.explain_setup or args.check_natural_reentry) and (args.check_interior or args.check_return):
                detail = parse_walk_diagnostics(lines)
                if not args.explain_setup:
                    detail = {key: value for key, value in detail.items()
                              if key == "automatic_edge_failures"}
                if detail:
                    walk_diagnostics[index] = detail
            if args.check_placement_recovery:
                for line in lines:
                    recovery = re.fullmatch(
                        rf"Native point {index} (interior|return) recovery steps verified \((\d+) steps\)", line)
                    if recovery:
                        target = interior_recoveries if recovery[1] == "interior" else return_recoveries
                        target[index] = int(recovery[2])
                    adjustment = re.fullmatch(
                        rf"Native point {index} (interior|return) recovery adjustments verified \((\d+) adjustments\)", line)
                    if adjustment:
                        target = interior_adjustments if adjustment[1] == "interior" else return_adjustments
                        target[index] = int(adjustment[2])
            if args.check_orbit_recovery and f"Native point {index} walked orbit recovery verified" in lines:
                walked_orbit_recoveries.append(index)
            if args.check_orbit_recovery and f"Native point {index} edge orbit recovery verified" in lines:
                edge_orbit_recoveries.append(index)
            if args.check_orbit_recovery and f"Native point {index} retained orbit recovery verified" in lines:
                orbit_recoveries.append(index)
            if args.check_interior and any(re.fullmatch(
                rf"Native point {index} interior walk verified \([1-9]\d* steps, \d+ attempts\)", line)
                for line in lines):
                interior_walks.append(index)
            if args.check_setup and any(
                line.startswith(f"Native point {index} live setup walk verified (") for line in lines
            ):
                setup_walks.append(index)
            if args.check_setup and f"Native point {index} setup placement recovery verified" in lines:
                setup_recoveries.append(index)
            if args.check_setup and f"Native point {index} walking checkpoint verified" in lines:
                walking_checkpoints.append(index)
            if args.check_setup and f"Native point {index} interior handoff verified" in lines:
                verified_handoffs.append(index)
            if args.check_return and any(
                line.startswith("Phase-three live return walk verified (") for line in lines
            ):
                return_walks.append(index)
            if args.check_return and "Phase-three direct edge return verified" in lines:
                direct_returns.append(index)
            if args.check_return and f"Native point {index} boundary recovery: passed" in lines:
                boundary_recoveries.append(index)
            if args.check_automatic_edge:
                # The route checker may run the walk twice. Keep the final
                # observation and require both observations to agree.
                observations = [tuple(map(int, match.groups())) for line in lines
                    if (match := re.fullmatch(
                        rf"Native point {index} automatic edge dispatch: phase=(\d+) reentered=([01])",
                        line))]
                if observations and len(set(observations)) == 1:
                    phase, entered = observations[0]
                    automatic_edges[index] = {"phase": phase, "reentered": bool(entered)}
            if args.check_reentry:
                for line in lines:
                    if line == f"Native point {index} natural reentry verified":
                        natural_reentries.append(index)
                    phase = re.fullmatch(rf"Native point {index} walked return clock phase (\d+)", line)
                    if phase:
                        walked_return_clock_phases[index] = int(phase[1])
                if f"Native point {index} walked reentry verified (clock=live)" in lines:
                    reentry_checkpoints.append(index)
                if f"Native point {index} walked reentry simulated" in lines:
                    simulated_reentry_clocks.append(index)
                if index in natural_reentries and index not in reentry_checkpoints:
                    reentry_checkpoints.append(index)
            if args.check_return and any(
                line.startswith("Phase-three edge round trip failed (") for line in lines
            ):
                failed_edge_roundtrips.append(index)
            for line in lines:
                goal_wait = re.fullmatch(
                    r"Native setup goal remains occupied after (\d+) ticks: "
                    r"goal=\((\d+),(\d+)\) party=\((\d+),(\d+)\)", line)
                if goal_wait and args.check_setup:
                    occupied_goals[index] = dict(zip(
                        ("ticks", "goal_x", "goal_y", "party_x", "party_y"),
                        map(int, goal_wait.groups())))
                if args.explain_setup:
                    occupancy = re.fullmatch(
                        r"Setup goal occupancy: samples=(\d+) slot_changes=(\d+) timer_changes=(\d+) marker=([01])", line)
                    if occupancy and index in occupied_goals:
                        occupied_goals[index].update(
                            samples=int(occupancy[1]), slot_changes=int(occupancy[2]),
                            timer_changes=int(occupancy[3]), marker=int(occupancy[4]))
                    actor_wait = re.fullmatch(
                        r"Setup actor wait exhausted: x=(\d+) y=(\d+) goal_x=(\d+) goal_y=(\d+) "
                        r"code=(\d+) flags=(\d+) replans=(\d+) tick=(\d+)(?: goal_wait=(\d+))?", line)
                    if actor_wait:
                        actor_waits[index] = dict(zip(
                            ("x", "y", "goal_x", "goal_y", "code", "flags", "replans", "tick"),
                            map(int, actor_wait.groups()[:8])))
                        if actor_wait[9] is not None:
                            actor_waits[index]["goal_wait"] = int(actor_wait[9])
                    blocker = re.fullmatch(
                        r"Setup blocker: group=(\d+) instance=(\d+) bound=([01]) position=(\d+) "
                        r"counter=(\d+) threshold=(\d+)", line)
                    if blocker and index in actor_waits:
                        actor_waits[index].setdefault("blockers", []).append(dict(zip(
                            ("group", "instance", "bound", "position", "counter", "threshold"),
                            map(int, blocker.groups()))))
                    elif blocker and index in occupied_goals:
                        occupied_goals[index]["blocker"] = dict(zip(
                            ("group", "instance", "bound", "position", "counter", "threshold"),
                            map(int, blocker.groups())))
                    motion = re.fullmatch(
                        r"Setup blocker motion: flags=(\d+) direction=(\d+) special=([01]) mobile=([01])", line)
                    if motion and index in occupied_goals:
                        occupied_goals[index]["motion"] = dict(zip(
                            ("flags", "direction", "special", "mobile"), map(int, motion.groups())))
                    exits = re.fullmatch(r"Setup blocker terrain exits: mask=(\d+)", line)
                    if exits and index in occupied_goals:
                        occupied_goals[index]["terrain_exit_mask"] = int(exits[1])
                    approach = re.fullmatch(
                        r"Setup blocker approach: direction=(\d+) target=(\d+) iris_open=([01]) status=(-?\d+)", line)
                    if approach and index in occupied_goals:
                        occupied_goals[index]["approach"] = dict(zip(
                            ("direction", "target", "iris_open", "status"), map(int, approach.groups())))
                    placement = re.fullmatch(
                        r"Placement context: x=(\d+) y=(\d+) source=(\d+) flags=(\d+) timer=(\d+) cell=(\d+)"
                        r"(?: record_high=(\d+) party_x=(-?\d+) party_y=(-?\d+))?", line)
                    if placement:
                        placement_contexts[index] = dict(zip(
                            ("x", "y", "source", "flags", "timer", "cell", "record_high", "party_x", "party_y"),
                            (int(value) for value in placement.groups() if value is not None)))
                    target = re.fullmatch(r"Placement target: cell=(\d+) status=(-?\d+)", line)
                    if target and index in placement_contexts:
                        placement_contexts[index].update(target_cell=int(target[1]), target_status=int(target[2]))
                    snapshot = re.fullmatch(
                        r"Native live placement snapshot: position=\((\d+),(\d+)\) source=(\d+) "
                        r"state=(\d+) flags=(\d+) timer=(\d+) raw=(\d+) party=\((-?\d+),(-?\d+)\)"
                        r"(?: record_high=(\d+) target=(\d+))?", line)
                    if snapshot:
                        live_placement_snapshots[index] = dict(zip(
                            ("x", "y", "source", "state", "flags", "timer", "raw", "party_x", "party_y",
                             "record_high", "target"),
                            (int(value) for value in snapshot.groups() if value is not None)))
                    selection = re.fullmatch(
                        r"Placement party selection: facing=(\d+) selector=(\d+) "
                        r"potential_mask=(\d+) at_source=([01])(?: at_target=([01]))?"
                        r"(?: inactive_mask=(\d+) active_match_mask=(\d+) direction_mask=(\d+))?", line)
                    if selection:
                        placement_selections[index] = dict(zip(
                            ("facing", "selector", "potential_mask", "at_source", "at_target",
                             "inactive_mask", "active_match_mask", "direction_mask"),
                            (int(value) for value in selection.groups() if value is not None)))
                    controls = re.fullmatch(
                        r"Placement recovery controls: steps=(\d+) committed=(\d+) turns=(\d+) checked=([01])", line)
                    if controls:
                        placement_recovery_controls[index] = dict(zip(
                            ("steps", "committed", "turns", "checked"), map(int, controls.groups())))
                    retry = re.fullmatch(r"Marker retry directions: mask=(\d+)", line)
                    if retry:
                        marker_retry_directions[index] = int(retry[1])
                    waiting = re.fullmatch(
                        r"Waiting placement context: position=\((\d+),(\d+)\) source=(\d+) "
                        r"state=(\d+) flags=(\d+) timer=(\d+) cell=(\d+) target=(\d+) "
                        r"party=\((-?\d+),(-?\d+)\)", line)
                    if waiting:
                        live_placement_snapshots[index] = dict(zip(
                            ("x", "y", "source", "state", "flags", "timer", "raw", "target",
                             "party_x", "party_y"), map(int, waiting.groups())))
                    wait = re.fullmatch(r"Setup path after wait: ticks=(\d+) available=([01]) length=(\d+) result=(-?\d+)", line)
                    if wait:
                        setup_waits[index] = {"ticks": int(wait[1]), "available": wait[2] == "1",
                                              "length": int(wait[3]), "result": int(wait[4])}
                match = re.fullmatch(r"Pending placement pass at ring offset \d+ \(reason=([a-z ]+)\)", line)
                if not match:
                    match = re.fullmatch(r"Native live event: placement=1 offset=\d+ reason=([a-z ]+) "
                                         r"group=\d+ boundary=\d+", line)
                if match and match.group(1) in {
                    "none", "record", "table or map bounds", "movement boundary",
                    "destination marker", "source marker", "map effect", "step record", "unknown",
                    "expiration effect", "pending redraw", "position effect"
                }:
                    placement_reasons[index] = match.group(1)
                if line.startswith(f"Native point {index} terrain:"):
                    terrain.append(line)
                if args.explain_setup and line.startswith(f"Native point {index} setup boundary:"):
                    boundaries.append(line)
                if args.explain_setup and line.startswith("Setup path after wait:"):
                    boundaries.append(f"Route {index} {line}")
                if args.explain_setup and (
                    line.startswith("Native live walk stopped at (") or
                    line.startswith("Pending placement pass at ring offset ")
                ):
                    # Keep diagnostics limited to position, tick and offset.
                    detail = line.split(" (source=", 1)[0]
                    boundaries.append(f"Route {index} {detail}")
            if f"Native point {index} sealed edge recovery verified" in lines:
                sealed_edge_recoveries.append(index)
            if args.check_interior:
                for line in lines:
                    pause = re.fullmatch(
                        rf"Native point {index} sealed interior pause recovery: (verified|failed)", line)
                    if pause:
                        sealed_pause_recoveries[index] = pause[1] == "verified"
                    match = re.fullmatch(
                        rf"Native point {index} sealed wait: ticks=(\d+) passage=([01]) moved=([01]) result=(-?\d+)", line)
                    if match:
                        sealed_waits[index] = dict(zip(
                            ("ticks", "passage", "moved", "result"), map(int, match.groups())))
                    if line == f"Native point {index} sealed wait save verified":
                        sealed_wait_save_checks.append(index)
                    if line == f"Native point {index} sealed interior save verified":
                        sealed_interior_save_checks.append(index)
                    if (line == f"Native point {index} loaded sealed pause exit verified"
                            and index not in loaded_sealed_exits):
                        loaded_sealed_exits.append(index)
            if args.check_saves and f"Native point {index} save/load round trip passed" in lines:
                saves.append(index)
            if args.check_saves and f"Native point {index} flight checkpoint continuity verified" in lines:
                flight_checkpoints.append(index)
            if args.check_saves and f"Native point {index} iris animation checkpoint verified" in lines:
                iris_animation_checkpoints.append(index)
            if args.check_saves and f"Native point {index} occupied iris checkpoint verified" in lines:
                iris_occupied_checkpoints.append(index)
            no_setup_path = args.check_setup and any(
                line.startswith(f"Native point {index} setup walk: no static path")
                for line in lines)
            static_comparison = None
            if no_setup_path and args.compare_static_original:
                static_comparison = compare_static_original(args.compare_static_original,
                    landing_parameters_for_route(run.stdout, index))
                static_comparisons[index] = static_comparison
                emit(f"Route {index} static comparison: " + static_comparison)
            handoff_match = None
            if (args.compare_handoff_original and
                    f"Native point {index} interior handoff verified" in lines):
                handoff_match = compare_handoff_original(args.compare_handoff_original,
                    landing_parameters_for_route(run.stdout, index))
                handoff_comparisons[index] = handoff_match
                emit(f"Route {index} handoff comparison: " + ("matched" if handoff_match else "failed"))
            elif args.compare_handoff_original and any(
                    line.startswith("Native setup goal remains occupied after ") for line in lines):
                # The landing entry exists even if the subsequent setup walk
                # never reaches its waypoint. Keep these results separate.
                entry_match = compare_handoff_original(args.compare_handoff_original,
                    landing_parameters_for_route(run.stdout, index))
                occupied_entry_comparisons[index] = entry_match
                emit(f"Route {index} occupied-goal entry comparison: " +
                     ("matched" if entry_match else "failed"))
            failure_prefix = f"Native point {index} route audit: "
            has_failure = any(line.startswith(failure_prefix) for line in lines)
            step_saves_valid = False
            if args.check_every_step and index in setup_walks:
                saves_match = next((re.fullmatch(
                    rf"Native point {index} step saves verified \((\d+) steps\)", line)
                    for line in lines if line.startswith(f"Native point {index} step saves verified ")), None)
                walk_match = next((re.fullmatch(
                    rf"Native point {index} setup walk: handoff passed \((\d+) steps, \d+ openings\)", line)
                    for line in lines if line.startswith(f"Native point {index} setup walk: handoff passed ")), None)
                iris_match = next((re.fullmatch(
                    rf"Native point {index} iris corner saves verified \((\d+) openings, (\d+) saves\)", line)
                    for line in lines if line.startswith(f"Native point {index} iris corner saves verified ")), None)
                step_saves_valid = bool(saves_match and walk_match and saves_match[1] == walk_match[1]
                    and iris_match and int(iris_match[2]) == 4 * int(iris_match[1]))
                if step_saves_valid:
                    step_save_checks.append(index)
                if args.check_interior and index in interior_walks:
                    # Retries walk from the same handoff to a different waypoint.
                    # Pair the final walk's saves with its own step count.
                    retry = f"Native point {index} retrying a different interior waypoint"
                    last_retry = max((i for i, line in enumerate(lines) if line == retry), default=-1)
                    walk_lines = lines[last_retry + 1:]
                    interior_walk = next((re.fullmatch(
                        rf"Native point {index} interior walk verified \(([1-9]\d*) steps, \d+ attempts\)", line)
                        for line in walk_lines if line.startswith(f"Native point {index} interior walk verified ")), None)
                    interior_saves = next((re.fullmatch(
                        rf"Native point {index} interior step saves verified \(([1-9]\d*) steps\)", line)
                        for line in walk_lines if line.startswith(f"Native point {index} interior step saves verified ")), None)
                    if interior_walk and interior_saves and interior_walk[1] == interior_saves[1]:
                        interior_step_save_checks.append(index)
                if args.check_return:
                    return_steps = next((re.fullmatch(
                        r"Phase-three return edge reached in (\d+) steps and saved", line)
                        for line in lines if line.startswith("Phase-three return edge reached in ")), None)
                    return_saves = next((re.fullmatch(
                        rf"Native point {index} return step saves verified \((\d+) steps\)", line)
                        for line in lines if line.startswith(f"Native point {index} return step saves verified ")), None)
                    if return_steps and return_saves and return_steps[1] == return_saves[1]:
                        return_step_save_checks.append(index)
            placement_pass = any(line.startswith(("Pending placement pass at ring offset ",
                                                    "Native live event: placement=1 "))
                                 for line in lines)
            if run.returncode not in (0, 1) or (run.returncode == 0 and has_failure):
                reason = "audit process failed"
            elif (args.check_interior and args.check_saves and
                  index in sealed_pause_recoveries and
                  sealed_pause_recoveries[index] and index not in sealed_interior_save_checks):
                reason = "sealed interior save not verified"
            elif args.check_natural_reentry and any(
                line.startswith(f"Native point {index} no reachable checked return carving found")
                for line in lines
            ):
                reason = "no reachable checked return carving"
            elif args.check_return and f"Native point {index} return walk failed" in lines:
                reason = "phase-three return walk failed"
            elif args.check_interior and f"Native point {index} interior walk failed" in lines:
                wait = sealed_waits.get(index, {})
                if (wait.get("ticks", 0) > 0 and wait.get("result") == 0 and
                        wait.get("passage") == 0 and wait.get("moved") == 0):
                    reason = "live interior sealed after bounded wait"
                else:
                    reason = ("live interior stopped at pending placement pass" if placement_pass
                              else "live interior walk failed")
            elif args.check_setup and has_failure and any(
                line.startswith("Pending placement pass at ring offset ") for line in lines):
                reason = "live setup stopped at pending placement pass"
            elif args.check_setup and index in occupied_goals:
                reason = "live setup goal occupied"
            elif args.check_setup and index in actor_waits:
                wait = actor_waits[index]
                reason = ("live setup goal occupied" if
                          (wait["x"], wait["y"]) == (wait["goal_x"], wait["goal_y"])
                          else "live setup path occupied")
            elif args.check_setup and run.returncode != 0 and any(
                line.startswith("Native live walk stopped at (") and
                re.search(r"result(?:=| )1(?:\s|$)", line)
                for line in lines):
                placement = any(line.startswith("Pending group ") and
                    re.search(r"\bwrites=[1-9][0-9]*\b", line) for line in lines)
                reason = ("live setup stopped at pending placement pass" if placement_pass else
                          "live setup stopped at pending placement" if placement else
                          "live setup stopped at pending event")
            elif no_setup_path and (run.returncode == 0 or
                f"Native point {index} route audit: static setup walk failed" in lines or
                f"Native point {index} route audit: setup walk failed" in lines):
                reason = ("setup waypoint statically unreachable in original and native maps"
                    if static_comparison is not None and re.fullmatch(
                        r"original reachable=False, native reachable=False, "
                        r"graph differences=0, verifier exit=0"
                        r"(?:, (?:original|native) minimum blocked steps=\d+)*",
                        static_comparison)
                    else "setup waypoint unreachable")
            elif (run.returncode == 0 and
                  f"Native point {index} has no surface; landing rejection verified" in lines):
                # The native check succeeds when an empty surface is rejected.
                # No dungeon or save checkpoint exists for this route.
                reason = "no landing marker"
            elif run.returncode == 0:
                reason = ("save/load not verified" if args.check_saves and index not in saves
                          else "passed")
                if (reason == "passed" and args.check_saves and index in sealed_waits
                        and index not in sealed_wait_save_checks):
                    reason = "sealed wait save not verified"
                if (reason == "passed" and args.check_saves and index in sealed_edge_recoveries
                        and index in sealed_waits and index not in loaded_sealed_exits):
                    reason = "loaded sealed pause exit not verified"
                if reason == "passed" and args.check_saves and index not in flight_checkpoints:
                    reason = "flight checkpoint continuity not verified"
                if args.check_setup:
                    if index not in setup_walks and f"Native point {index} setup walk: not applicable" not in lines:
                        reason = "live setup walk not verified"
                    elif index in setup_walks and f"Native point {index} interior handoff verified" not in lines:
                        reason = "interior handoff or save not verified"
                    elif index in setup_walks and index not in walking_checkpoints:
                        short_walk = any(re.fullmatch(
                            rf"Native point {index} setup walk: handoff passed \([01] steps, \d+ openings\)", line)
                            for line in lines)
                        if not short_walk:
                            reason = "walking checkpoint save not verified"
                if args.check_orbit_recovery and reason == "passed" and index in setup_walks and index not in orbit_recoveries:
                    reason = "retained orbit recovery not verified"
                if args.check_every_step and reason == "passed" and index in setup_walks and not step_saves_valid:
                    reason = "per-step save continuity not verified"
                if (args.check_orbit_recovery and args.check_interior and reason == "passed"
                        and index in interior_walks and index not in walked_orbit_recoveries):
                    reason = "walked orbit recovery not verified"
                if args.check_interior and reason == "passed" and index in setup_walks and index not in interior_walks:
                    reason = "live interior walk not verified"
                if (args.check_every_step and args.check_interior and reason == "passed"
                        and index in interior_walks and index not in interior_step_save_checks):
                    reason = "interior per-step save continuity not verified"
                if args.check_return and reason == "passed" and index in setup_walks:
                    if index not in return_walks and index not in direct_returns:
                        reason = "live return not verified"
                    elif args.check_every_step and index not in return_step_save_checks:
                        reason = "return per-step save continuity not verified"
                    elif index not in boundary_recoveries:
                        reason = "boundary recovery not verified"
                    elif args.check_automatic_edge and index not in automatic_edges:
                        reason = "automatic edge dispatch not verified"
                    elif (args.check_automatic_edge and automatic_edges[index]["phase"] >= 2
                          and not automatic_edges[index]["reentered"]):
                        reason = "dispatchable automatic edge did not reenter"
                    elif args.check_reentry and index not in reentry_checkpoints:
                        reason = ("walked reentry required a simulated clock"
                                  if index in simulated_reentry_clocks
                                  else "walked reentry not verified")
                    elif args.check_natural_reentry and index not in natural_reentries:
                        reason = "natural reentry not verified"
                if reason == "passed" and not any(
                    line.startswith(f"Native point {index} route check passed at (") or
                    line == f"Native point {index} landing panel passage verified"
                    for line in lines
                ):
                    reason = "route completion not verified"
            else:
                prefix = f"Native point {index} route audit: "
                reason = next((line[len(prefix):] for line in lines
                               if line.startswith(prefix)), "unclassified failure")
                if reason == "passed":
                    reason = "audit process failed"
            if handoff_match is False:
                reason = "original setup handoff comparison failed"
            if args.require_landing and reason == "no landing marker":
                reason = "required landing marker missing"
            outcomes[reason].append(index)
    if seed is not None:
        emit(f"Navigation seed: {seed}")
    for reason, indices in sorted(outcomes.items()):
        detail = "" if reason == "no landing marker" else " " + ", ".join(map(str, indices))
        emit(f"{reason}: {len(indices)}{detail}")
    for line in terrain:
        emit(line)
    for line in boundaries:
        emit(line)
    if args.check_saves:
        emit(f"Save/load verified: {len(saves)}" +
              (" " + ", ".join(map(str, saves)) if saves else ""))
        emit(f"Flight checkpoints verified: {len(flight_checkpoints)}")
        emit(f"Iris animation checkpoints verified: {len(iris_animation_checkpoints)}")
        emit(f"Occupied iris checkpoints verified: {len(iris_occupied_checkpoints)}")
    if args.check_setup:
        emit(f"Live setup walks verified: {len(setup_walks)}" +
              (" " + ", ".join(map(str, setup_walks)) if setup_walks else ""))
        emit(f"Walking checkpoints verified: {len(walking_checkpoints)}")
    if args.check_every_step:
        emit(f"Per-step save walks verified: {len(step_save_checks)}")
    if args.check_orbit_recovery:
        emit(f"Retained orbit recoveries verified: {len(orbit_recoveries)}")
        emit(f"Idle edge orbit recoveries verified: {len(edge_orbit_recoveries)}")
    if args.check_interior:
        emit(f"Live interior walks verified: {len(interior_walks)}")
    if args.check_return:
        emit(f"Live return walks verified: {len(return_walks)}" +
              (" " + ", ".join(map(str, return_walks)) if return_walks else ""))
        emit(f"Direct edge returns verified: {len(direct_returns)}" +
              (" " + ", ".join(map(str, direct_returns)) if direct_returns else ""))
        emit(f"Sealed edge recoveries verified: {len(sealed_edge_recoveries)}" +
             (" " + ", ".join(map(str, sealed_edge_recoveries)) if sealed_edge_recoveries else ""))
        emit(f"Boundary recoveries verified: {len(boundary_recoveries)}" +
              (" " + ", ".join(map(str, boundary_recoveries)) if boundary_recoveries else ""))
        emit(f"Failed edge round trips: {len(failed_edge_roundtrips)}" +
              (" " + ", ".join(map(str, failed_edge_roundtrips)) if failed_edge_roundtrips else ""))
    status = 2 if timed_out else int(any(
        reason not in ("passed", "no landing marker") for reason in outcomes))
    summary = {"seed": seed, "status": status, "routes_checked": len(args.route),
               "outcomes": dict(sorted(outcomes.items()))}
    if args.check_saves:
        summary["save_load"] = saves
        summary["flight_checkpoints"] = flight_checkpoints
        summary["iris_animation_checkpoints"] = iris_animation_checkpoints
        summary["iris_occupied_checkpoints"] = iris_occupied_checkpoints
    if args.check_setup:
        summary["live_setup"] = setup_walks
        summary["setup_placement_recoveries"] = setup_recoveries
        summary["walking_checkpoints"] = walking_checkpoints
        summary["placement_reasons"] = placement_reasons
    if args.check_every_step:
        summary["step_save_checks"] = step_save_checks
        if args.check_interior:
            summary["interior_step_save_checks"] = interior_step_save_checks
        if args.check_return:
            summary["return_step_save_checks"] = return_step_save_checks
    if args.check_orbit_recovery:
        summary["retained_orbit_recoveries"] = orbit_recoveries
        summary["walked_orbit_recoveries"] = walked_orbit_recoveries
        summary["edge_orbit_recoveries"] = edge_orbit_recoveries
    if args.check_interior:
        summary["live_interior"] = interior_walks
        continuous = set(setup_walks) & set(verified_handoffs) & set(interior_walks)
        continuous.difference_update(setup_recoveries, interior_recoveries, interior_adjustments)
        summary["continuous_setup_interior"] = sorted(continuous)
    if args.check_interior:
        summary["sealed_waits"] = sealed_waits
        summary["sealed_pause_recoveries"] = sealed_pause_recoveries
        summary["sealed_wait_save_checks"] = sealed_wait_save_checks
        summary["sealed_interior_save_checks"] = sealed_interior_save_checks
        summary["loaded_sealed_exits"] = loaded_sealed_exits
    if args.explain_setup:
        summary["setup_waits"] = setup_waits
        summary["placement_contexts"] = placement_contexts
        summary["live_placement_snapshots"] = live_placement_snapshots
        summary["placement_selections"] = placement_selections
        summary["marker_retry_directions"] = marker_retry_directions
        summary["placement_recovery_controls"] = placement_recovery_controls
        summary["actor_waits"] = actor_waits
        summary["occupied_goals"] = occupied_goals
    if (args.explain_setup or args.check_natural_reentry) and (args.check_interior or args.check_return):
        summary["walk_diagnostics"] = walk_diagnostics
    if args.compare_static_original:
        summary["static_comparisons"] = static_comparisons
    if args.compare_handoff_original:
        summary["handoff_comparisons"] = handoff_comparisons
        summary["occupied_entry_comparisons"] = occupied_entry_comparisons
    if args.check_return:
        summary["live_return"] = return_walks
        summary["direct_return"] = direct_returns
        summary["sealed_edge_recovery"] = sealed_edge_recoveries
        summary["boundary_recovery"] = boundary_recoveries
        summary["failed_edge_roundtrips"] = failed_edge_roundtrips
    if args.check_automatic_edge:
        summary["automatic_edges"] = automatic_edges
    if args.check_placement_recovery:
        summary["interior_recovery_steps"] = interior_recoveries
        summary["return_recovery_steps"] = return_recoveries
        summary["interior_recovery_adjustments"] = interior_adjustments
        summary["return_recovery_adjustments"] = return_adjustments
    if args.check_reentry:
        summary["reentry_checkpoints"] = reentry_checkpoints
        summary["natural_reentries"] = natural_reentries
        summary["simulated_reentry_clocks"] = simulated_reentry_clocks
        summary["walked_return_clock_phases"] = walked_return_clock_phases
        if args.check_interior:
            summary["continuous_reentry"] = sorted(continuous & (set(return_walks) | set(direct_returns)) &
                set(boundary_recoveries) & set(reentry_checkpoints) - set(return_recoveries) - set(return_adjustments))
    return status, report, summary


def landing_parameters_for_route(output, route):
    """Exclude diagnostic fixture landings performed in the same process."""
    tagged = re.findall(r"^Landing parameters [^\n]* route=(\d+)$", output, re.MULTILINE)
    if not tagged:
        # Older executables emit untagged parameters. Their comparison still
        # requires a unique handoff.
        return output
    return "\n".join(line for line in output.splitlines()
                     if re.fullmatch(r"Landing parameters .+ route=" + str(route), line))


def compare_static_original(paths, output):
    """Keep the report to connectivity evidence, without copying original data."""
    words = re.findall(r"Landing parameters ax=([0-9a-fA-F]{4}) bx=([0-9a-fA-F]{4}) "
                       r"cx=([0-9a-fA-F]{4}) dx=([0-9a-fA-F]{4})", output)
    if len(set(words)) != 1:
        return "no unique handoff parameters"
    verifier = Path(__file__).with_name("verify_captive_landing_steps.py")
    command = [sys.executable, str(verifier), *map(str, paths), "--all-cells",
               "--setup-connectivity", "--explain-connectivity",
               *(str(int(word, 16)) for word in words[0])]
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=120, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return "local comparison could not complete"
    match = re.search(r"original waypoint reachable=(True|False), native waypoint reachable=(True|False), "
                      r"graph differences=(\d+)", result.stdout)
    if not match:
        # Keep executable output private while distinguishing a failed
        # verifier from a successful run with an unexpected report format.
        if result.returncode:
            return f"local comparison failed (verifier exit={result.returncode})"
        return "local comparison produced no connectivity result"
    report = (f"original reachable={match[1]}, native reachable={match[2]}, "
              f"graph differences={match[3]}, verifier exit={result.returncode}")
    minimums = re.findall(r"(original|native) minimum blocked steps=(\d+)", result.stdout)
    if minimums:
        report += ", " + ", ".join(f"{name} minimum blocked steps={count}" for name, count in minimums)
    return report


def compare_handoff_original(paths, output):
    """Compare the reached two-stage handoff without retaining original data."""
    words = re.findall(r"Landing parameters ax=([0-9a-fA-F]{4}) bx=([0-9a-fA-F]{4}) "
                       r"cx=([0-9a-fA-F]{4}) dx=([0-9a-fA-F]{4})", output)
    if len(set(words)) != 1:
        return False
    ax, bx, cx, dx = (int(word, 16) for word in words[0])
    if cx != 2:
        return False
    gm, cappo, helper = paths
    verifier = Path(__file__).with_name("verify_captive_setup_execution.py")
    try:
        result = subprocess.run(
            [sys.executable, str(verifier), str(gm), str(cappo), str(helper),
             "--landing-chain", "--check-entry-steps", "--", str(ax), str(bx), str(dx)],
            capture_output=True, text=True, timeout=120, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return False
    return (result.returncode == 0 and bool(re.search(
        r"CAPPO setup executions=2, differences=0, fields=\{\}", result.stdout))
        and "Live entry steps compared=4" in result.stdout)


if __name__ == "__main__":
    raise SystemExit(main())

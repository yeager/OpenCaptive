#!/usr/bin/env python3
"""Verify native play and transit resume using local media and isolated saves."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile



def marked_landing_routes(report, route_count):
    """Validate a complete audit and return its marked routes."""
    outcomes = report.get("outcomes", {})
    if not isinstance(outcomes, dict):
        raise ValueError("invalid landing outcomes")
    seen = set()
    for routes in outcomes.values():
        if not isinstance(routes, list) or any(type(r) is not int or
                not 1 <= r <= route_count for r in routes):
            raise ValueError("invalid landing route")
        if seen.intersection(routes) or len(set(routes)) != len(routes):
            raise ValueError("duplicate landing route")
        seen.update(routes)
    if seen != set(range(1, route_count + 1)):
        raise ValueError("incomplete landing audit")
    marked = seen - set(outcomes.get("no landing marker", []))
    if not marked:
        raise ValueError("no landing markers verified")
    return marked, outcomes


def forward_landing_gaps(report, route_count=150):
    """Require live setup, interior movement and saves on every marked route."""
    marked, outcomes = marked_landing_routes(report, route_count)
    evidence = ("live_setup", "continuous_setup_interior", "live_interior",
                "save_load", "interior_step_save_checks", "step_save_checks")
    gaps = {}
    for key in evidence:
        present = report.get(key)
        if not isinstance(present, list) or any(type(r) is not int for r in present):
            raise ValueError(f"missing landing evidence: {key}")
        if marked - set(present):
            gaps[key] = sorted(marked - set(present))
    if marked - set(outcomes.get("passed", [])):
        gaps["outcomes"] = sorted(marked - set(outcomes.get("passed", [])))
    return gaps


def strict_landing_gaps(report, route_count=150):
    """Return missing evidence for each marked route in a complete audit."""
    marked, outcomes = marked_landing_routes(report, route_count)
    evidence = ("live_setup", "continuous_setup_interior", "live_return",
                "continuous_reentry", "save_load", "interior_step_save_checks",
                "return_step_save_checks")
    gaps = {}
    for key in evidence:
        present = report.get(key)
        if not isinstance(present, list) or any(type(r) is not int for r in present):
            raise ValueError(f"missing landing evidence: {key}")
        missing = marked - set(present)
        if missing:
            gaps[key] = sorted(missing)
    failed = marked - set(outcomes.get("passed", []))
    if failed:
        gaps["outcomes"] = sorted(failed)
    return gaps


def verify_strict_landings(executable, data, audit, env, seeds, timeout, forward_only=False):
    ok = True
    for seed in seeds:
        scope = "live interior movement and saves" if forward_only else "natural reentry"
        print(f"Checking all landing routes with {scope}, seed {seed}", flush=True)
        command = [sys.executable, str(audit), str(executable), str(data),
                   "--seed", str(seed), "--route-timeout", str(timeout),
                   "--check-every-step", "--json"]
        command += (["--check-interior"] if forward_only else
                    ["--check-natural-reentry", "--return-wait-ticks", "4096"])
        try:
            result = subprocess.run(command, env=env, stdout=subprocess.PIPE,
                                    stderr=subprocess.PIPE, text=True,
                                    timeout=timeout + 30, check=False)
            reports = json.loads(result.stdout)["seeds"]
            if len(reports) != 1 or reports[0].get("seed") != seed:
                raise ValueError("unexpected seed report")
            gaps = (forward_landing_gaps if forward_only else strict_landing_gaps)(reports[0])
            if gaps or result.returncode:
                print(f"Seed {seed} has unverified landing evidence "
                      f"(exit {result.returncode}): {json.dumps(gaps, sort_keys=True)}")
                ok = False
        except (subprocess.TimeoutExpired, ValueError, KeyError, IndexError, OSError) as error:
            print(f"Seed {seed} landing audit unavailable: {type(error).__name__}")
            ok = False
    return ok


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data_dir", type=Path)
    parser.add_argument("build_dir", type=Path)
    parser.add_argument("--timeout", type=int, default=240, metavar="SECONDS",
                        help="time limit per game process (1–3600 seconds)")
    parser.add_argument("--strict-landings", action="store_true",
                        help="also require continuous walks, natural reentry and saves on every marked route")
    parser.add_argument("--forward-landings", action="store_true",
                        help="also require live setup, interior movement and saves on every marked route for seeds 0, 1, 2 and 7")
    parser.add_argument("--strict-seed", type=int, action="append",
                        help="seed for the strict audit, repeatable; defaults to 0, 1, 2 and 7")
    parser.add_argument("--forward-seed", type=int, action="append",
                        help="seed for the forward audit, repeatable; defaults to 0, 1, 2 and 7")
    args = parser.parse_args()
    if args.strict_seed and not args.strict_landings:
        parser.error("--strict-seed requires --strict-landings")
    if args.strict_seed and any(not 0 <= seed <= 65535 for seed in args.strict_seed):
        parser.error("--strict-seed must be between 0 and 65535")
    if args.forward_seed and not args.forward_landings:
        parser.error("--forward-seed requires --forward-landings")
    if args.forward_seed and any(not 0 <= seed <= 65535 for seed in args.forward_seed):
        parser.error("--forward-seed must be between 0 and 65535")
    if not 1 <= args.timeout <= 3600:
        parser.error("--timeout must be between 1 and 3600 seconds")
    data = args.data_dir.resolve(strict=True)
    build = args.build_dir.resolve(strict=True)
    executable = build / ("opencaptive.exe" if os.name == "nt" else "opencaptive")
    if not data.is_dir() or not executable.is_file():
        parser.error("a local data directory and a built OpenCaptive are required")

    # Ignore inherited diagnostic settings and isolate every writable profile.
    base_env = {key: value for key, value in os.environ.items()
                if not key.startswith("OPEN_CAPTIVE_")}
    base_env.update(SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    with tempfile.TemporaryDirectory(prefix="opencaptive-local-flow-") as temporary:
        root = Path(temporary)
        # Share only the asset cache. Profiles and their saves remain isolated.
        cache_home = root / "asset-cache"
        cache_home.mkdir()
        base_env["OPEN_CAPTIVE_CACHE_HOME"] = str(cache_home)
        # These Mission 0001 routes have locally verified landing markers.
        # Require the actual walk and save checkpoints for every route.
        routes = [1, 43, 108, 124, 136]
        audit_profile = root / "landing-audit"
        audit_profile.mkdir()
        audit_env = dict(base_env, HOME=str(audit_profile),
                         OPEN_CAPTIVE_SAVE_DIR=str(audit_profile))
        print("Checking native landing routes and save checkpoints", flush=True)
        audit = Path(__file__).with_name("audit_captive_landings.py")
        if args.forward_landings and not verify_strict_landings(
                executable, data, audit, audit_env,
                list(dict.fromkeys(args.forward_seed or [0, 1, 2, 7])), args.timeout,
                forward_only=True):
            return 1
        if args.strict_landings and not verify_strict_landings(
                executable, data, audit, audit_env,
                list(dict.fromkeys(args.strict_seed or [0, 1, 2, 7])), args.timeout):
            return 1
        command = [sys.executable, str(audit), str(executable), str(data),
                   "--seed", "0", "--route-timeout", str(args.timeout),
                   "--check-automatic-edge", "--check-saves", "--json"]
        for route in routes:
            command.extend(("--route", str(route)))
        try:
            result = subprocess.run(command, env=audit_env, stdout=subprocess.PIPE,
                                    stderr=subprocess.PIPE, text=True,
                                    timeout=args.timeout + 30, check=False)
            report = json.loads(result.stdout)["seeds"][0]
            verified = (result.returncode == 0 and
                        all(report.get(key) == routes for key in
                            ("live_setup", "walking_checkpoints", "save_load",
                             "boundary_recovery")) and
                        set(report.get("automatic_edges", {})) == set(map(str, routes)))
        except (subprocess.TimeoutExpired, ValueError, KeyError, IndexError):
            verified = False
        if not verified:
            print("Native landing route checkpoints were not verified")
            return 1
        # A marker can move during the cooldown before a planned step. The
        # interior walker must avoid that interrupted cell on its next attempt.
        print("Checking interrupted interior approaches", flush=True)
        interrupted_routes = [17, 136]
        command = [sys.executable, str(audit), str(executable), str(data),
                   "--seed", "9", "--route-timeout", str(args.timeout),
                   "--check-interior", "--check-every-step", "--json"]
        for route in interrupted_routes:
            command.extend(("--route", str(route)))
        try:
            result = subprocess.run(command, env=audit_env, stdout=subprocess.PIPE,
                                    stderr=subprocess.PIPE, text=True,
                                    timeout=args.timeout + 30, check=False)
            report = json.loads(result.stdout)["seeds"][0]
            verified = result.returncode == 0 and all(
                report.get(key) == interrupted_routes for key in
                ("live_setup", "continuous_setup_interior", "live_interior",
                 "interior_step_save_checks", "save_load"))
        except (subprocess.TimeoutExpired, ValueError, KeyError, IndexError):
            verified = False
        if not verified:
            print("Interrupted interior approaches were not verified")
            return 1
        # Check the normal party first. A synthetic slow party then exercises
        # the narrow-passage retreat at the timing that originally exposed it.
        print("Checking a blocked native setup passage", flush=True)
        retreat_env = dict(audit_env, OPEN_CAPTIVE_VERIFY_SETUP_WALK="1",
                           OPEN_CAPTIVE_VERIFY_LIVE_WALK="1",
                           OPEN_CAPTIVE_VERIFY_INTERIOR_WALK="1")
        verified = True
        for slow_fixture in (False, True):
            env = dict(retreat_env)
            if slow_fixture:
                env["OPEN_CAPTIVE_VERIFY_SLOW_PARTY_FIXTURE"] = "1"
            try:
                result = subprocess.run(
                    [str(executable), "--data", str(data), "--captive-route-index-check",
                     "108", "--captive-audit-seed", "2"], env=env,
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                    timeout=args.timeout, check=False)
                required = ["Native point 108 interior handoff verified",
                            "Native point 108 route check passed"]
                if slow_fixture:
                    required.append("Native point 108 setup retreats verified")
                verified = result.returncode == 0 and all(m in result.stdout for m in required)
            except subprocess.TimeoutExpired:
                verified = False
            if not verified:
                break
        if not verified:
            print("Blocked native setup passage was not verified")
            return 1
        print("Checking saved-map recovery from an invalid dungeon route", flush=True)
        recovery_env = dict(audit_env, OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR=str(audit_profile),
                            OPEN_CAPTIVE_VERIFY_SETUP_WALK="1", OPEN_CAPTIVE_VERIFY_LIVE_WALK="1")
        try:
            result = subprocess.run([str(executable), "--data", str(data),
                "--captive-route-index-check", "1", "--captive-audit-seed", "0"],
                env=recovery_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                text=True, timeout=args.timeout + 30, check=False)
            verified = result.returncode == 0 and all(message in result.stdout for message in (
                "Native saved-map recovery verified", "Native advanced-seed map recovery verified"))
        except subprocess.TimeoutExpired:
            verified = False
        if not verified:
            print("Native saved-map recovery was not verified")
            return 1
        print("Checking chained departure save and re-landing", flush=True)
        try:
            result = subprocess.run([str(executable), "--data", str(data),
                "--captive-route-index-check", "43", "--captive-audit-seed", "0"],
                env=recovery_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                text=True, timeout=args.timeout + 30, check=False)
            verified = result.returncode == 0 and all(message in result.stdout for message in (
                "Native chained departure save verified",
                "Native setup landing abandonment and chained re-landing verified"))
        except subprocess.TimeoutExpired:
            verified = False
        if not verified:
            print("Chained departure save was not verified")
            return 1
        print("Checking sealed landing save and pause recovery", flush=True)
        sealed_env = dict(audit_env, OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR=str(audit_profile),
                          OPEN_CAPTIVE_VERIFY_SETUP_WALK="1", OPEN_CAPTIVE_VERIFY_LIVE_WALK="1",
                          OPEN_CAPTIVE_VERIFY_INTERIOR_WALK="1", OPEN_CAPTIVE_VERIFY_RETURN_WALK="1",
                          OPEN_CAPTIVE_VERIFY_PLACEMENT_RECOVERY="1",
                          OPEN_CAPTIVE_RETURN_WAIT_TICKS="4096")
        # These alternate maps have misleading static connectivity results.
        # Require the live setup, interior and return, including saved steps.
        for route in (140, 88):
            walked_env = dict(sealed_env, OPEN_CAPTIVE_VERIFY_EVERY_STEP_SAVE="1")
            try:
                result = subprocess.run([str(executable), "--data", str(data),
                    "--captive-route-index-check", str(route), "--captive-audit-seed", "0"],
                    env=walked_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                    text=True, timeout=args.timeout + 30, check=False)
                verified = result.returncode == 0 and all(message in result.stdout for message in (
                    f"Native point {route} live setup walk verified",
                    f"Native point {route} interior walk verified",
                    f"Native point {route} interior step saves verified",
                    "Phase-three live return walk verified"))
            except subprocess.TimeoutExpired:
                verified = False
            if not verified:
                print(f"Native alternate interior and return were not verified for route {route}")
                return 1
        for seed, route in ((0, 68), (0, 108), (0, 136), (7, 138)):
            try:
                result = subprocess.run([str(executable), "--data", str(data),
                    "--captive-route-index-check", str(route), "--captive-audit-seed", str(seed)],
                    env=sealed_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                    text=True, timeout=args.timeout + 30, check=False)
                sealed = f"Native point {route} sealed edge recovery verified" in result.stdout
                walked = f"Native point {route} interior walk verified" in result.stdout
                verified = result.returncode == 0 and (walked or (sealed and all(
                    f"Native point {route} {message}" in result.stdout for message in
                    ("sealed wait save verified", "loaded sealed pause exit verified"))))
            except subprocess.TimeoutExpired:
                verified = False
            if not verified:
                print(f"Sealed landing recovery was not verified for seed {seed}, route {route}")
                return 1
        # Exercise a placement pause and a waypoint that becomes blocked
        # during the live walk. Require saves along both walked paths.
        print("Checking live return recovery and per-step saves", flush=True)
        for seed, route in ((3, 17), (1, 44)):
            result = None
            report = {}
            command = [sys.executable, str(audit), str(executable), str(data),
                       "--seed", str(seed), "--route", str(route),
                       "--route-timeout", str(args.timeout), "--check-interior",
                       "--check-return", "--check-placement-recovery", "--check-every-step", "--json"]
            try:
                result = subprocess.run(command, env=audit_env, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, text=True,
                                        timeout=args.timeout + 30, check=False)
                report = json.loads(result.stdout)["seeds"][0]
                verified = result.returncode == 0 and all(report.get(key) == [route] for key in (
                    "continuous_setup_interior", "live_return", "interior_step_save_checks",
                    "return_step_save_checks", "save_load"))
            except (subprocess.TimeoutExpired, ValueError, KeyError, IndexError):
                verified = False
            if not verified:
                print(f"Native return recovery checkpoints were not verified for route {route}")
                if result is not None:
                    print(f"Audit exit status {result.returncode}")
                    if result.stderr:
                        print(result.stderr[-4000:])
                    if report:
                        print({key: report.get(key) for key in (
                            "continuous_setup_interior", "live_return", "interior_step_save_checks",
                            "return_step_save_checks", "save_load")})
                return 1
        for name, checks in (
            ("native flow", (("--captive-route-check", False),
                             ("--captive-flow-check", False))),
            ("transit restart", (("--captive-flow-check", True),
                                 ("--captive-continue-check", True))),
            ("probe restart", (("--captive-flow-check", False),
                               ("--captive-continue-check", False))),
        ):
            profile = root / {"native flow": "native", "transit restart": "transit",
                              "probe restart": "probe"}[name]
            profile.mkdir()
            env = dict(base_env, HOME=str(profile), OPEN_CAPTIVE_SAVE_DIR=str(profile),
                       OPEN_CAPTIVE_ISOLATED_FLOW_CHECK="1",
                       OPEN_CAPTIVE_FLOW_TIMEOUT_SECONDS=str(args.timeout))
            if name == "probe restart":
                env["OPEN_CAPTIVE_PROBE_RESTART_CHECK"] = "1"
            for option, transit in checks:
                if transit:
                    env["OPEN_CAPTIVE_TRANSIT_CHECK"] = "1"
                if name == "native flow" and option == "--captive-flow-check":
                    env["OPEN_CAPTIVE_TOUCH_CONTROLS"] = "1"
                print(f"Checking {name} {option}", flush=True)
                try:
                    result = subprocess.run(
                        [str(executable), "--data", str(data), option], env=env,
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                        text=True, timeout=args.timeout + 30, check=False)
                except subprocess.TimeoutExpired:
                    print(f"{name} timed out")
                    return 1
                if result.returncode:
                    print(f"{name} failed with exit status {result.returncode}")
                    lines = result.stdout.splitlines()
                    errors = [line for line in lines if any(word in line.lower() for word in
                              ("sanitizer", "runtime error", "timed out", "failed", "could not",
                               "ended early", "unexpected", "assertion"))]
                    print("\n".join(dict.fromkeys(errors + lines[-12:])))
                    return 1
                if name == "probe restart":
                    expected = ("Native dungeon probe view saved for process restart"
                                if option == "--captive-flow-check" else
                                "Native probe view restart and dungeon return verified")
                    if expected not in result.stdout:
                        print("Native probe view restart was not verified")
                        return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native coalesced suspension verified" not in result.stdout):
                    print("Native coalesced suspension was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native flight background clock restoration verified" not in result.stdout):
                    print("Native flight background clock was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native reserved destination mouse selection verified" not in result.stdout):
                    print("Native reserved destination mouse selection was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native new game atlas reload verified" not in result.stdout):
                    print("Native new game atlas reload was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        ("Native retained orbit touch and key resume verified" not in result.stdout or
                         "Native menu-to-dungeon flow check passed" not in result.stdout)):
                    print("Native retained orbit and retarget flow was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Flow check: sidestep save and facing restored" not in result.stdout):
                    print("Native sidestep save and facing were not restored")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Flow check: native turns and sidesteps verified" not in result.stdout):
                    print("Native turns and sidesteps were not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native waypoint obstacle clicks verified" not in result.stdout):
                    print("Native waypoint obstacle hint was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native passage guide clicks verified" not in result.stdout):
                    print("Native passage guide clicks were not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native holomap status ORBIT click verified" not in result.stdout):
                    print("Native holomap status ORBIT click was not verified")
                    return 1
                if (name == "transit restart" and option == "--captive-continue-check" and
                        "Native orbit browse and find clicks verified" not in result.stdout):
                    print("Native orbit browse and find clicks were not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native navigation focus input boundary verified" not in result.stdout):
                    print("Native navigation focus input boundary was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native flight cancel button verified" not in result.stdout):
                    print("Native flight cancel button was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native holomap navigation controls visible" not in result.stdout):
                    print("Native holomap navigation controls were not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native holomap chip shortcut verified" not in result.stdout):
                    print("Native holomap chip shortcut was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native chip cancellation and mouse reconnection verified" not in result.stdout):
                    print("Native chip cancellation and mouse reconnection was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native runtime retry preview verified" not in result.stdout):
                    print("Native runtime retry preview was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native landing password interaction verified" not in result.stdout):
                    print("Native landing password interaction was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native touch pause and resume verified" not in result.stdout):
                    print("Native touch pause and resume was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native landing password records verified:" not in result.stdout):
                    print("Native landing password records were not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native center-button interaction and pickup verified" not in result.stdout):
                    print("Native center-button interaction was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native navigation back and help confirmation verified" not in result.stdout):
                    print("Native navigation back and help confirmation was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native dungeon party buttons verified" not in result.stdout):
                    print("Native dungeon party buttons were not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native dungeon sleep icon and wake verified" not in result.stdout):
                    print("Native dungeon sleep icon and wake were not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native dungeon monitor selection and return verified" not in result.stdout):
                    print("Native dungeon monitor selection and return was not verified")
                    return 1
                if (name == "native flow" and option == "--captive-flow-check" and
                        "Native touch droid panel and return verified" not in result.stdout):
                    print("Native touch droid panel and return was not verified")
                    return 1
        # Exercise repeated navigation resets through the native dispatcher.
        # This uses synthetic counter inputs and keeps all saves local.
        profile = root / "navigation-resets"
        profile.mkdir()
        env = dict(base_env, HOME=str(profile), OPEN_CAPTIVE_SAVE_DIR=str(profile),
                   OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR=str(profile),
                   OPEN_CAPTIVE_VERIFY_SETUP_WALK="1",
                   OPEN_CAPTIVE_VERIFY_LIVE_WALK="1",
                   OPEN_CAPTIVE_VERIFY_RETURN_WALK="1")
        print("Checking ten-cycle navigation reset continuity", flush=True)
        try:
            result = subprocess.run(
                [str(executable), "--data", str(data), "--captive-route-index-check",
                 "1", "--captive-audit-seed", "0"], env=env,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                timeout=args.timeout + 30, check=False)
        except subprocess.TimeoutExpired:
            print("Navigation reset check timed out")
            return 1
        if result.returncode or "Native ten-cycle navigation reset and save continuity verified" not in result.stdout:
            print("Navigation reset check failed")
            return 1
    print("Native flow and transit restart verified; temporary saves removed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

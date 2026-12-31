import contextlib
import io
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


FLOW = runpy.run_path(str(Path(__file__).resolve().parents[1] /
                          "tools" / "verify_captive_local_flow.py"))
MAIN = FLOW["main"]


class StrictLandingTests(unittest.TestCase):
    def report(self):
        return {
            "outcomes": {"passed": [1, 3], "no landing marker": [2]},
            **dict.fromkeys(("live_setup", "continuous_setup_interior", "live_return",
                             "continuous_reentry", "save_load", "interior_step_save_checks",
                             "return_step_save_checks"), [1, 3]),
        }

    def test_requires_walks_reentry_and_saves(self):
        report = self.report()
        check = FLOW["strict_landing_gaps"]
        self.assertEqual(check(report, 3), {})
        report["continuous_reentry"] = [1]
        report["return_step_save_checks"] = []
        self.assertEqual(check(report, 3), {
            "continuous_reentry": [3], "return_step_save_checks": [1, 3]})

    def test_forward_check_requires_continuous_walk_and_saves(self):
        report = self.report()
        report.update(live_interior=[1, 3], step_save_checks=[1, 3])
        check = FLOW["forward_landing_gaps"]
        self.assertEqual(check(report, 3), {})
        report["continuous_setup_interior"] = [1]
        report["interior_step_save_checks"] = [1]
        self.assertEqual(check(report, 3), {
            "continuous_setup_interior": [3], "interior_step_save_checks": [3]})
        del report["live_interior"]
        with self.assertRaises(ValueError):
            check(report, 3)

    def test_forward_audit_does_not_require_a_return_walk(self):
        report = self.report()
        report.update(seed=7, live_interior=[1, 3], step_save_checks=[1, 3])
        report["outcomes"]["no landing marker"] = [2, *range(4, 151)]
        result = subprocess.CompletedProcess([], 0, json.dumps({"seeds": [report]}))
        with patch("subprocess.run", return_value=result) as run, \
                contextlib.redirect_stdout(io.StringIO()):
            self.assertTrue(FLOW["verify_strict_landings"](
                "game", "data", "audit", {}, [7], 30, forward_only=True))
        command = run.call_args.args[0]
        self.assertIn("--check-interior", command)
        self.assertIn("--check-every-step", command)
        self.assertNotIn("--check-natural-reentry", command)

    def test_rejects_missing_duplicate_and_unmarked_audits(self):
        check = FLOW["strict_landing_gaps"]
        for outcomes in ({"passed": [1]}, {"passed": [1, 2], "no landing marker": [2, 3]},
                         {"no landing marker": [1, 2, 3]}):
            report = self.report()
            report["outcomes"] = outcomes
            with self.assertRaises(ValueError):
                check(report, 3)
        report = self.report()
        del report["live_return"]
        with self.assertRaises(ValueError):
            check(report, 3)


class FlowEnvironmentTests(unittest.TestCase):
    def test_forward_seed_validation(self):
        for extra in (["--forward-seed", "1"],
                      ["--forward-landings", "--forward-seed", "65536"]):
            with patch.object(sys, "argv", ["flow", "data", "build", *extra]), contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                MAIN()
            self.assertEqual(error.exception.code, 2)

    def test_forward_seed_selection(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / ("opencaptive.exe" if sys.platform == "win32" else "opencaptive")).touch()
            args = ["flow", str(root), str(root), "--forward-landings",
                    "--forward-seed", "7", "--forward-seed", "1", "--forward-seed", "7"]
            def verify(*a, **kw):
                self.assertEqual(a[4], [7, 1])
                self.assertTrue(kw["forward_only"])
                return False
            with patch.object(sys, "argv", args), patch.dict(
                    MAIN.__globals__, {"verify_strict_landings": verify}):
                self.assertEqual(MAIN(), 1)

    def test_profiles_share_only_temporary_asset_cache(self):
        caches = set()
        profiles = set()
        walked_routes = []

        def run(command, **kwargs):
            env = kwargs["env"]
            cache = Path(env["OPEN_CAPTIVE_CACHE_HOME"])
            profile = Path(env["OPEN_CAPTIVE_SAVE_DIR"])
            self.assertTrue(cache.is_dir())
            self.assertTrue(profile.is_dir())
            self.assertNotEqual(cache, profile)
            self.assertEqual(env["HOME"], str(profile))
            caches.add(cache)
            profiles.add(profile)
            if any(str(arg).endswith("audit_captive_landings.py") for arg in command):
                if "--check-interior" in command and "--seed" in command and \
                        command[command.index("--seed") + 1] == "9":
                    routes = [17, 136]
                    self.assertEqual(command[command.index("--seed") + 1], "9")
                    report = dict.fromkeys(("live_setup", "continuous_setup_interior",
                                            "live_interior", "interior_step_save_checks",
                                            "save_load"), routes)
                    return subprocess.CompletedProcess(command, 0,
                        json.dumps({"seeds": [report]}))
                if "--check-every-step" in command:
                    route = int(command[command.index("--route") + 1])
                    walked_routes.append((int(command[command.index("--seed") + 1]), route))
                    report = dict.fromkeys(("continuous_setup_interior", "live_return",
                                            "interior_step_save_checks", "return_step_save_checks",
                                            "save_load"), [route])
                    return subprocess.CompletedProcess(command, 0,
                        json.dumps({"seeds": [report]}))
                routes = [1, 43, 108, 124, 136]
                report = dict.fromkeys(("live_setup", "walking_checkpoints", "save_load",
                                        "boundary_recovery"), routes)
                report["automatic_edges"] = {str(route): {} for route in routes}
                return subprocess.CompletedProcess(command, 0,
                    json.dumps({"seeds": [report]}))
            if "--captive-route-index-check" in command:
                route = int(command[command.index("--captive-route-index-check") + 1])
                if route == 108 and "--captive-audit-seed" in command and \
                    command[command.index("--captive-audit-seed") + 1] == "2":
                    self.assertEqual(env["OPEN_CAPTIVE_VERIFY_LIVE_WALK"], "1")
                    self.assertEqual(env["OPEN_CAPTIVE_VERIFY_INTERIOR_WALK"], "1")
                    return subprocess.CompletedProcess(command, 0,
                        "Native point 108 setup retreats verified\n"
                        "Native point 108 interior handoff verified\n"
                        "Native point 108 route check passed\n")
                if route == 43:
                    return subprocess.CompletedProcess(command, 0,
                        "Native chained departure save verified\n"
                        "Native setup landing abandonment and chained re-landing verified\n")
                if route in (140, 88):
                    self.assertEqual(env["OPEN_CAPTIVE_VERIFY_EVERY_STEP_SAVE"], "1")
                    self.assertEqual(env["OPEN_CAPTIVE_VERIFY_RETURN_WALK"], "1")
                    return subprocess.CompletedProcess(command, 0,
                        f"Native point {route} live setup walk verified\n"
                        f"Native point {route} interior walk verified\n"
                        f"Native point {route} interior step saves verified\n"
                        "Phase-three live return walk verified\n")
                if route in (68, 108, 136, 138):
                    if route == 138:
                        self.assertEqual(command[command.index("--captive-audit-seed") + 1], "7")
                    self.assertEqual(env["OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR"], str(profile))
                    return subprocess.CompletedProcess(command, 0,
                        f"Native point {route} sealed edge recovery verified\n"
                        f"Native point {route} sealed wait save verified\n"
                        f"Native point {route} loaded sealed pause exit verified\n")
            return subprocess.CompletedProcess(command, 0,
                "Native saved-map recovery verified\n"
                "Native advanced-seed map recovery verified\n"
                "Native runtime retry preview verified\n"
                "Native new game atlas reload verified\n"
                "Native reserved destination mouse selection verified\n"
                "Native flight background clock restoration verified\n"
                "Native coalesced suspension verified\n"
                "Native retained orbit touch and key resume verified\n"
                "Native menu-to-dungeon flow check passed\n"
                "Native navigation focus input boundary verified\n"
                "Native flight cancel button verified\n"
                "Native holomap navigation controls visible\n"
                "Native holomap status ORBIT click verified\n"
                "Native dungeon probe view saved for process restart\n"
                "Native probe view restart and dungeon return verified\n"
                "Native waypoint obstacle clicks verified\n"
                "Flow check: native turns and sidesteps verified\n"
                "Flow check: sidestep save and facing restored\n"
                "Native passage guide clicks verified\n"
                "Native orbit browse and find clicks verified\n"
                "Native holomap chip shortcut verified\n"
                "Native chip cancellation and mouse reconnection verified\n"
                "Native landing password interaction verified\n"
                "Native landing password records verified: 2\n"
                "Native touch pause and resume verified\n"
                "Native center-button interaction and pickup verified\n"
                "Native navigation back and help confirmation verified\n"
                "Native dungeon party buttons verified\n"
                "Native dungeon sleep icon and wake verified\n"
                "Native dungeon monitor selection and return verified\n"
                "Native touch droid panel and return verified\n"
                "Native ten-cycle navigation reset and save continuity verified\n")

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / ("opencaptive.exe" if sys.platform == "win32" else "opencaptive")).touch()
            with patch.object(sys, "argv", ["flow", str(root), str(root)]), \
                 patch("subprocess.run", side_effect=run), contextlib.redirect_stdout(io.StringIO()) as output:
                self.assertEqual(MAIN(), 0, output.getvalue())
        self.assertEqual(len(caches), 1)
        self.assertEqual(len(profiles), 5)
        self.assertEqual(walked_routes, [(3, 17), (1, 44)])
        self.assertTrue(all(not path.exists() for path in caches | profiles))


if __name__ == "__main__":
    unittest.main()

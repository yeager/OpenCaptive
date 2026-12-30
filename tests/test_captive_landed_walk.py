import importlib.util
from pathlib import Path
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location(
    "walk", Path(__file__).resolve().parents[1] / "tools/verify_captive_landed_walk.py")
walk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(walk)


class LandedWalkTest(unittest.TestCase):
    def test_positions_include_blocked_steps(self):
        result = walk.walk_positions("start 2 3 2\n48 1 2 4 2\n50 0 2 4 2\n",
                                     ["48", "50"])
        self.assertEqual(result, [(2, 3, 2), (2, 4, 2), (2, 4, 2)])

    def test_reject_incomplete_or_reordered_steps(self):
        for output in ("start 2 3 2\n", "start 2 3 2\n50 1 2 4 2\n",
                       "start 2 3 2\n48 2 2 4 2\n"):
            with self.assertRaises(ValueError):
                walk.walk_positions(output, ["48"])

    def test_snapshot_requires_position(self):
        with patch.object(walk.subprocess, "check_output",
                          return_value="DS:1663 player=(23,20) facing=2 raw=AC\n"):
            self.assertEqual(walk.snapshot_position("map", "dump", "1663"), (23, 20, 2))
        with patch.object(walk.subprocess, "check_output", return_value="invalid"):
            with self.assertRaises(ValueError):
                walk.snapshot_position("map", "dump", "1663")

import sys
from pathlib import Path
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify_captive_landing_steps import (minimum_blocked_steps, reachable_cells,
                                         return_connection_verified, step_blocked)


class StepGateTests(unittest.TestCase):
    def test_live_special_statuses_do_not_override_markers(self):
        for status in (0xFA, 0xFB, 0xFD):
            self.assertTrue(step_blocked(status, 0))
            self.assertFalse(step_blocked(status, 0, True))
            self.assertTrue(step_blocked(status, 0x80, True))
        for status in (0xFC, 0xFE, 0xFF):
            self.assertTrue(step_blocked(status, 0, True))
        self.assertFalse(step_blocked(0, 0, True))


class MinimumBlockedStepsTests(unittest.TestCase):
    def test_return_requires_both_graphs_to_reach_edge(self):
        edge = (1, 0)
        start = {(0, 0)}
        connected = start | {edge}
        self.assertFalse(return_connection_verified(start, start, edge))
        self.assertFalse(return_connection_verified(connected, start, edge))
        self.assertFalse(return_connection_verified(start, connected, edge))
        self.assertTrue(return_connection_verified(connected, connected, edge))

    def test_reachable_cells_respects_direction(self):
        blocks = [True] * 8
        blocks[3] = False
        self.assertEqual(reachable_cells(blocks, (0, 0), 2, 1), {(0, 0), (1, 0)})
        self.assertEqual(reachable_cells(blocks, (1, 0), 2, 1), {(1, 0)})
        with self.assertRaises(ValueError):
            reachable_cells(blocks, (2, 0), 2, 1)

    def test_prefers_open_detour(self):
        blocks = [False] * (3 * 2 * 4)
        blocks[3] = True
        self.assertEqual(minimum_blocked_steps(blocks, (0, 0), (1, 0), 3, 2), [])

    def test_directed_block_and_start_at_goal(self):
        blocks = [True] * (2 * 1 * 4)
        blocks[4 + 1] = False
        self.assertEqual(minimum_blocked_steps(blocks, (0, 0), (1, 0), 2, 1), [(1, 0)])
        self.assertEqual(minimum_blocked_steps(blocks, (1, 0), (0, 0), 2, 1), [])
        self.assertEqual(minimum_blocked_steps(blocks, (0, 0), (0, 0), 2, 1), [])

    def test_invalid_graph(self):
        with self.assertRaises(ValueError):
            minimum_blocked_steps([], (0, 0), (1, 0), 2, 1)
        with self.assertRaises(ValueError):
            minimum_blocked_steps([False] * 8, (0, 0), (2, 0), 2, 1)


if __name__ == "__main__":
    unittest.main()

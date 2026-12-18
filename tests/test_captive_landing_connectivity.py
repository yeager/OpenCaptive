import sys
from pathlib import Path
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify_captive_landing_steps import minimum_blocked_steps


class MinimumBlockedStepsTests(unittest.TestCase):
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

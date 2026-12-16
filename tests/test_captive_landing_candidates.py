import importlib.util
from pathlib import Path
import sys
import unittest

sys.dont_write_bytecode = True
SPEC = importlib.util.spec_from_file_location(
    "landing_candidates", Path(__file__).resolve().parents[1] / "tools/check_captive_landing_candidates.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class ReachableAxisTest(unittest.TestCase):
    def test_offsets_outside_drawing_window(self):
        points = MODULE.reachable_axis_points(56, 0, 57)
        target = MODULE.point_coordinate(4661, 56, 0)
        self.assertIn(target, points)
        self.assertGreater(points[target], 112)
        self.assertEqual((points[target] - 57) % 4, 0)

    def test_all_scales_preserve_lattice_and_projection(self):
        for scale in range(9):
            points = MODULE.reachable_axis_points(72, scale, 73)
            for point, offset in points.items():
                self.assertEqual((offset - 73) % 4, 0)
                self.assertEqual(MODULE.point_coordinate(offset, 72, scale), point)
        self.assertEqual(MODULE.reachable_axis_points(72, 9, 72), {})


if __name__ == "__main__":
    unittest.main()

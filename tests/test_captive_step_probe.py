"""Ensure movement probes exercise terrain rather than an unpowered party."""
import subprocess
import sys
import unittest


class MovementProbeTests(unittest.TestCase):
    helper = sys.argv.pop(1)

    def values(self, *args):
        return list(map(int, subprocess.check_output([self.helper, *args]).split()))

    def test_setup_direct_has_open_floor_and_blocked_markers(self):
        values = self.values("--setup-direct")
        self.assertEqual(len(values), 4 * 128 * 4 * 2)
        self.assertTrue(all(value in (0, 1) for value in values))
        self.assertTrue(all(values[1::2]))
        for direction in range(4):
            self.assertEqual(values[(0x20 * 4 + direction) * 2], 0)

    def test_generated_setup_checks_both_open_and_blocked_steps(self):
        values = self.values("--generated-setup-steps", "0", "0", "2", "0")
        self.assertEqual(len(values), 64 * 32 * 4)
        self.assertEqual(set(values), {0, 1})

    def test_return_chain_generates_the_same_reentry_as_direct_setup(self):
        for params in (("1", "2", "3"), ("12", "350", "77"),
                       ("65535", "65535", "65535")):
            with self.subTest(params=params):
                direct = subprocess.check_output([self.helper, "--reentry-result", *params])
                chained = subprocess.check_output([self.helper, "--return-chain-result", *params])
                self.assertEqual(chained, direct)


if __name__ == "__main__":
    unittest.main()

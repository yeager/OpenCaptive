import importlib.util
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location(
    "setup_target", ROOT / "tools/verify_captive_setup_target.py")
setup_target = importlib.util.module_from_spec(spec)
sys.dont_write_bytecode = True
spec.loader.exec_module(setup_target)


class SetupTargetTest(unittest.TestCase):
    def test_reads_active_segment(self):
        memory = bytearray(0x100000)
        base = 0x1663 * 16
        for offset, value in ((0x8CFD, 1), (0x5E86, 2), (0x92EC, 42),
                              (0x9320, 2), (0x92E0, 0), (0x8CF5, 21),
                              (0x8CF7, 9)):
            struct.pack_into("<H", memory, base + offset, value)
        self.assertEqual(setup_target.read_setup_target(memory, 0x1663),
                         (1, (2, 42, 2, 0), (21, 9)))

    def test_rejects_invalid_dump_and_segment(self):
        with self.assertRaises(ValueError):
            setup_target.read_setup_target(b"", 0)
        with self.assertRaises(ValueError):
            setup_target.read_setup_target(bytes(0x100000), 0xFFFF)

    def test_map_comparison_uses_live_parameters_and_propagates_failure(self):
        memory = bytearray(0x100000)
        for offset, value in ((0x8CFD, 1), (0x5E86, 2), (0x92EC, 42),
                              (0x9320, 2), (0x8CF5, 21), (0x8CF7, 9)):
            struct.pack_into("<H", memory, offset, value)
        with tempfile.TemporaryDirectory() as directory:
            dump = Path(directory) / "state.dmp"
            dump.write_bytes(memory)
            argv = ["verify", str(dump), "0", "waypoint", "--map-helper", "map"]
            with patch.object(sys, "argv", argv), \
                 patch.object(setup_target.subprocess, "check_output", return_value="21 9"), \
                 patch.object(setup_target.subprocess, "run", return_value=SimpleNamespace(returncode=1)) as run:
                self.assertEqual(setup_target.main(), 1)
                self.assertEqual(run.call_args.args[0][1:],
                                 ["--compare-gm", str(dump), "0", "2", "42", "2", "0"])


if __name__ == "__main__":
    unittest.main()

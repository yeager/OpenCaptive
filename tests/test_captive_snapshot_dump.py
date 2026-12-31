"""Exercise the diagnostic CLI with synthetic dungeon and navigation buffers."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


class SnapshotDumpTest(unittest.TestCase):
    def test_live_position_is_not_an_entry_handoff(self):
        memory = bytearray(0x100000)
        base = 0x1663 * 16
        map_at = base + 0x7CB3
        memory[base + 0x5E80] = 20
        memory[base + 0x5E82] = 16
        memory[base + 0x5E84] = 2
        memory[map_at:map_at + 2048] = bytes([0x1E]) * 2048
        with tempfile.TemporaryDirectory() as directory:
            dump = Path(directory) / "synthetic.bin"

            def run(mode):
                dump.write_bytes(memory)
                return subprocess.run([HELPER, mode, str(dump), "1663"],
                                      capture_output=True, text=True)

            self.assertNotEqual(run("--dungeon-snapshot-at").returncode, 0)
            for i in range(16):
                memory[map_at + 64 * (8 + i) + 16] = 0x80
            for i in range(12):
                memory[map_at + 64 * 16 + 16 + i] = 0x2C
            memory[map_at + 64 * 16 + 20] = 0xAC
            result = run("--dungeon-snapshot-at")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("player=(20,16) facing=2 raw=AC", result.stdout)
            self.assertNotEqual(run("--dungeon-handoff-at").returncode, 0)
            for cell in (0xA0, 0xA1, 0xA6):
                memory[map_at + 64 * 16 + 20] = cell
                result = run("--dungeon-snapshot-at")
                self.assertEqual(result.returncode, 0, result.stderr)
            memory[map_at + 64 * 16 + 20] = 0x9E
            self.assertNotEqual(run("--dungeon-snapshot-at").returncode, 0)


if __name__ == "__main__":
    HELPER = sys.argv.pop(1)
    unittest.main()

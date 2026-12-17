import importlib.util
from pathlib import Path
import unittest


@unittest.skipUnless(importlib.util.find_spec("unicorn"), "Unicorn is optional")
class LiveReturnStateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = Path(__file__).resolve().parents[1] / "tools/verify_captive_navigation_return.py"
        spec = importlib.util.spec_from_file_location("return_verifier", path)
        cls.verifier = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.verifier)

    def test_reads_only_the_selected_segment(self):
        memory = bytearray(0x100000)
        base = 0x1663 * 16
        memory[base + 0x9297] = 0xFF
        memory[base + 0x92e4:base + 0x92e6] = (51).to_bytes(2, "little")
        memory[base + 0x92e0:base + 0x92e2] = (0x1234).to_bytes(2, "little")
        state = self.verifier.read_live_return_state(memory, 0x1663)
        self.assertEqual((state.dirty, state.point_index, state.seed), (255, 51, 0x1234))
        self.assertEqual(self.verifier.read_live_return_state(memory, 0).dirty, 0)

    def test_rejects_invalid_dump_segment_and_index(self):
        read = self.verifier.read_live_return_state
        with self.assertRaises(ValueError):
            read(b"", 0)
        memory = bytearray(0x100000)
        for segment in (-1, 0xFFFF):
            with self.assertRaises(ValueError):
                read(memory, segment)
        memory[0x92e4:0x92e6] = (151).to_bytes(2, "little")
        with self.assertRaises(ValueError):
            read(memory, 0)


if __name__ == "__main__":
    unittest.main()

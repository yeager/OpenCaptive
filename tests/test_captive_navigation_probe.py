import os
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest


class NavigationProbeTest(unittest.TestCase):
    def test_return_state_keeps_segments_separate(self):
        root = Path(__file__).resolve().parents[1]
        memory = bytearray(0x100000)
        for segment, phase, counter, dirty in ((0x1663, 3, 17, 255), (0x0E3F, 1, 4, 0)):
            base = segment * 16
            struct.pack_into("<H", memory, base + 0x8CFD, phase)
            struct.pack_into("<H", memory, base + 0x92F4, counter)
            for offset, value in ((0x5E95, phase + 1), (0x601D, counter),
                                  (0x601F, counter + 1), (0x92D6, dirty)):
                struct.pack_into("<H", memory, base + offset, value)
            memory[base + 0x9297] = dirty
        struct.pack_into("<H", memory, 0x0E3F * 16 + 0x601F, 2)
        with tempfile.TemporaryDirectory() as directory:
            dump = Path(directory) / "memory.bin"
            dump.write_bytes(memory)
            env = dict(os.environ, CAPPO_NAVIGATION_DS="1663", CAPPO_DGROUP_DS="0E3F")
            result = subprocess.run([sys.executable, str(root / "tools/check_captive_navigation_phase.py"),
                                     "--return-state", str(dump)], env=env,
                                    capture_output=True, text=True, check=True)
            state = json.loads(result.stdout)
            self.assertEqual((state["navigation"]["phase"], state["navigation"]["counter"],
                              state["navigation"]["dirty"]), (3, 17, 255))
            self.assertEqual((state["dgroup"]["phase"], state["dgroup"]["counter"],
                              state["dgroup"]["dirty"]), (1, 4, 0))
            self.assertEqual((state["navigation"]["interaction_position"],
                              state["navigation"]["landing_record_a"],
                              state["navigation"]["landing_record_b"],
                              state["navigation"]["event"]), (4, 17, 18, 255))
            self.assertEqual(state["dgroup"]["landing_record_a"], 4)
            self.assertFalse(state["navigation"]["landing_gate"])
            self.assertTrue(state["dgroup"]["landing_gate"])

    def test_compact_reports_live_dungeon_fields(self):
        root = Path(__file__).resolve().parents[1]
        memory = bytearray(0x100000)
        base = 0x1663 * 16
        for offset, value in ((0x98E0, 6), (0x98BA, 3), (0x5E80, 23),
                              (0x5E82, 18), (0x8CFD, 1), (0x8CF5, 22),
                              (0x8CF7, 22), (0x931E, 2), (0x92D6, 0x5B),
                              (0x92D8, 4), (0x92EA, 1), (0x8D75, 65535),
                              (0x9320, 2), (0x92F4, 17), (0x92E4, 43),
                              (0x92E0, 123)):
            struct.pack_into("<H", memory, base + offset, value)
        memory[base + 0x5E84] = 2
        memory[base + 0x9297] = 255
        with tempfile.TemporaryDirectory() as directory:
            dump = Path(directory) / "memory.bin"
            dump.write_bytes(memory)
            env = dict(os.environ, CAPPO_NAVIGATION_DS="1663", CAPPO_DGROUP_DS="0E3F")
            command = [sys.executable, str(root / "tools/check_captive_navigation_phase.py")]
            result = subprocess.run(command + ["--compact", str(dump), "6"], env=env,
                                    capture_output=True, text=True, check=True)
            self.assertEqual(result.stdout.strip(),
                "phase=6 action=3 player=(23,18) facing=2 setup_target=(22,22) "
                "dungeon_phase=1 return_phase=2 event=0x005B aux=0x0004 "
                "dirty=0xFF return=0x0001 dispatch_context=0xFFFF selector=2 "
                "counter=17 return_point=43 seed=123")
            self.assertNotEqual(subprocess.run(command + ["--compact", str(dump), "5"],
                env=env, capture_output=True).returncode, 0)


if __name__ == "__main__":
    unittest.main()

import os
from pathlib import Path
import runpy
import unittest
from unittest.mock import patch


SCRIPT = Path(__file__).resolve().parents[1] / 'tools' / 'verify_captive_flight_sweep.py'
isolated_environment = runpy.run_path(str(SCRIPT))['isolated_environment']


class FlightSweepEnvironmentTests(unittest.TestCase):
    def test_isolates_game_settings_and_save_paths(self):
        with patch.dict(os.environ, {
            'HOME': '/private/home',
            'OPEN_CAPTIVE_SAVE_DIR': '/private/saves',
            'OPEN_CAPTIVE_TRANSIT_CHECK': '1',
            'SDL_VIDEODRIVER': 'native',
            'PATH': '/bin',
        }, clear=True):
            env = isolated_environment('/temporary/profile')
        self.assertEqual(env['HOME'], '/temporary/profile')
        self.assertEqual(env['OPEN_CAPTIVE_SAVE_DIR'], '/temporary/profile')
        self.assertEqual(env['OPEN_CAPTIVE_FLIGHT_SWEEP_SAVE_DIR'], '/temporary/profile')
        self.assertNotIn('OPEN_CAPTIVE_TRANSIT_CHECK', env)
        self.assertEqual(env['SDL_VIDEODRIVER'], 'dummy')
        self.assertEqual(env['PATH'], '/bin')


if __name__ == '__main__':
    unittest.main()

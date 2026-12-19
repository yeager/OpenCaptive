import contextlib
import io
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


MAIN = runpy.run_path(str(Path(__file__).resolve().parents[1] /
                          "tools" / "verify_captive_local_flow.py"))["main"]


class FlowEnvironmentTests(unittest.TestCase):
    def test_profiles_share_only_temporary_asset_cache(self):
        caches = set()
        profiles = set()

        def run(command, **kwargs):
            env = kwargs["env"]
            cache = Path(env["OPEN_CAPTIVE_CACHE_HOME"])
            profile = Path(env["OPEN_CAPTIVE_SAVE_DIR"])
            self.assertTrue(cache.is_dir())
            self.assertTrue(profile.is_dir())
            self.assertNotEqual(cache, profile)
            self.assertEqual(env["HOME"], str(profile))
            caches.add(cache)
            profiles.add(profile)
            return subprocess.CompletedProcess(command, 0,
                "Native landing password interaction verified\n"
                "Native touch pause and resume verified\n"
                "Native touch droid panel and return verified\n"
                "Native ten-cycle navigation reset and save continuity verified\n")

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / ("opencaptive.exe" if sys.platform == "win32" else "opencaptive")).touch()
            with patch.object(sys, "argv", ["flow", str(root), str(root)]), \
                 patch("subprocess.run", side_effect=run), contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(MAIN(), 0)
        self.assertEqual(len(caches), 1)
        self.assertEqual(len(profiles), 3)
        self.assertTrue(all(not path.exists() for path in caches | profiles))


if __name__ == "__main__":
    unittest.main()

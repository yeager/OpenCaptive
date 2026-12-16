import pathlib
import subprocess
import sys
import tempfile
import unittest

from tools.check_no_original_media import is_local_media_path


class MediaGuardTests(unittest.TestCase):
    def test_paths(self):
        for path in ("data/CAPPO.ExE", "assets/captive/frame.png",
                     "local/reference-frames/frame.png", "saves/game.SAV",
                     ".opencaptive/anything", "assets/menu/game-cover.png"):
            self.assertTrue(is_local_media_path(path), path)
        for path in ("src/main.c", "assets/icon.svg", "docs/Game-Preservation.md"):
            self.assertFalse(is_local_media_path(path), path)

    def test_index_includes_forced_files(self):
        script = pathlib.Path(__file__).resolve().parents[1] / "tools/check_no_original_media.py"
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run(["git", "init", "-q"], cwd=directory, check=True)
            path = pathlib.Path(directory) / "local.EXE"
            path.write_text("synthetic test data", encoding="utf-8")
            subprocess.run(["git", "add", "-f", path.name], cwd=directory, check=True)
            result = subprocess.run([sys.executable, str(script)], cwd=directory,
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn(path.name, result.stderr)

    def test_local_comparison_uses_index_content(self):
        script = pathlib.Path(__file__).resolve().parents[1] / "tools/check_no_original_media.py"
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            local = root / "local"
            local.mkdir()
            (local / "original.dat").write_bytes(b"synthetic original")
            subprocess.run(["git", "init", "-q"], cwd=root, check=True)
            renamed = root / "renamed.txt"
            renamed.write_bytes(b"synthetic original")
            subprocess.run(["git", "add", renamed.name], cwd=root, check=True)
            renamed.write_bytes(b"different working tree content")
            result = subprocess.run([sys.executable, str(script), "--local-data", str(local)],
                                    cwd=root, capture_output=True, text=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn(renamed.name, result.stderr)
            subprocess.run(["git", "add", renamed.name], cwd=root, check=True)
            result = subprocess.run([sys.executable, str(script), "--local-data", str(local)],
                                    cwd=root, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()

import pathlib
import subprocess
import sys
import tempfile
import unittest

from tools.check_no_original_media import has_media_signature, is_local_media_path


class MediaGuardTests(unittest.TestCase):
    def test_paths(self):
        for path in ("data/CAPPO.ExE", "assets/captive/frame.png",
                     "local/reference-frames/frame.png", "saves/game.SAV",
                     ".opencaptive/anything", "assets/menu/game-cover.png",
                     "docs/screenshot.PNG", "recordings/game.MP4", "audio/local.wav"):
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

    def test_outgoing_history_includes_removed_media(self):
        script = pathlib.Path(__file__).resolve().parents[1] / "tools/check_no_original_media.py"
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            def git(*args):
                return subprocess.check_output(["git", *args], cwd=root, text=True).strip()
            git("init", "-q")
            git("config", "user.name", "Test")
            git("config", "user.email", "test@example.invalid")
            (root / "readme.txt").write_text("initial", encoding="utf-8")
            git("add", ".")
            git("commit", "-qm", "initial")
            base = git("rev-parse", "HEAD")
            (root / "original.EXE").write_bytes(b"synthetic media")
            git("add", "-f", "original.EXE")
            git("commit", "-qm", "add")
            git("rm", "original.EXE")
            git("commit", "-qm", "remove")
            command = [sys.executable, str(script)]
            self.assertEqual(subprocess.run(command, cwd=root, capture_output=True).returncode, 0)
            result = subprocess.run(command + ["--range", base + "..HEAD"], cwd=root,
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn("original.EXE", result.stderr)

    def test_renamed_media_and_lfs_pointers_are_rejected(self):
        script = pathlib.Path(__file__).resolve().parents[1] / "tools/check_no_original_media.py"
        signatures = (b"MZ", b"PK\x03\x04", b"\x89PNG\r\n\x1a\n",
                      b"version https://git-lfs.github.com/spec/v1\n")
        for signature in signatures:
            self.assertTrue(has_media_signature(signature + b"synthetic"))
        self.assertTrue(has_media_signature(bytes(32769) + b"CD001"))
        self.assertFalse(has_media_signature(b"ordinary source text"))
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            subprocess.run(["git", "init", "-q"], cwd=root, check=True)
            for i, signature in enumerate(signatures):
                (root / f"renamed-{i}.txt").write_bytes(signature + b"synthetic")
            subprocess.run(["git", "add", "."], cwd=root, check=True)
            result = subprocess.run([sys.executable, str(script)], cwd=root,
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 1)
            for i in range(len(signatures)):
                self.assertIn(f"renamed-{i}.txt", result.stderr)

    def test_local_media_symlink_is_rejected(self):
        script = pathlib.Path(__file__).resolve().parents[1] / "tools/check_no_original_media.py"
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            subprocess.run(["git", "init", "-q"], cwd=root, check=True)
            (root / "shortcut").symlink_to("../.opencaptive/local-file")
            subprocess.run(["git", "add", "shortcut"], cwd=root, check=True)
            result = subprocess.run([sys.executable, str(script)], cwd=root,
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn("shortcut", result.stderr)

    def test_local_data_alias_is_rejected(self):
        script = pathlib.Path(__file__).resolve().parents[1] / "tools/check_no_original_media.py"
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            repo = root / "repo"
            repo.mkdir()
            local = root / "private-data"
            local.mkdir()
            (local / "original.dat").write_bytes(b"synthetic original")
            subprocess.run(["git", "init", "-q"], cwd=repo, check=True)
            (repo / "alias").symlink_to(local, target_is_directory=True)
            (repo / "shortcut").symlink_to("alias/original.dat")
            subprocess.run(["git", "add", "shortcut"], cwd=repo, check=True)
            result = subprocess.run([sys.executable, str(script), "--local-data", str(local)],
                                    cwd=repo, capture_output=True, text=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn("shortcut", result.stderr)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Unit tests for tools/mpc-filmstrip-preflight.sh."""
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().with_name("mpc-filmstrip-preflight.sh")


class FilmstripPreflightTests(unittest.TestCase):
    def test_clean_temp_removes_only_temp_img_and_checks_thresholds(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            temp_img = root / "temp_1234.img"
            keep_img = root / "keep_1234.img"
            temp_dir = root / "temp_dir.img"
            temp_img.write_bytes(b"stale")
            keep_img.write_bytes(b"keep")
            temp_dir.mkdir()

            ok = subprocess.run(
                ["sh", str(SCRIPT), "--check-dir", str(root), "--min-blocks-pct", "0", "--min-inodes-pct", "0", "--clean-temp"],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(ok.returncode, 0, ok.stderr)
            self.assertFalse(temp_img.exists())
            self.assertTrue(keep_img.exists())
            self.assertTrue(temp_dir.is_dir())

            fail = subprocess.run(
                ["sh", str(SCRIPT), "--check-dir", str(root), "--min-blocks-pct", "101"],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(fail.returncode, 1)
            self.assertIn("Insufficient filmstrip headroom", fail.stderr)

    def test_missing_dir_fails(self):
        res = subprocess.run(
            ["sh", str(SCRIPT), "--check-dir", "/nonexistent/filmstrips/dir"],
            capture_output=True, text=True, check=False,
        )
        self.assertEqual(res.returncode, 1)


if __name__ == "__main__":
    unittest.main()

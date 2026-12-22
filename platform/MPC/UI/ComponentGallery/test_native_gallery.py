"""Host-side contract tests; run real generation separately with reviewed upstream."""
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import native_gallery as gallery

class GalleryTests(unittest.TestCase):
    def test_examples_are_unbound(self):
        plan = gallery.plan()
        self.assertEqual(len(plan["pages"]), 5)
        for entries in plan["pages"].values():
            self.assertTrue(entries)
            self.assertTrue(all(entry["hostHandle"] is None for entry in entries))

    def test_existing_destination_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(ValueError):
                gallery.generate(Path(tmp), Path(tmp))

    def test_invalid_binding_rejected(self):
        with patch.object(gallery, "EXAMPLES", {"EQPage": [("dial", "Missing", "missing")]}):
            with self.assertRaises(ValueError):
                gallery.plan()

if __name__ == "__main__":
    unittest.main()

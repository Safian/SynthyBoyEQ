#!/usr/bin/env python3
"""Packaging regression tests with tiny ELF header fixtures and no MPC access."""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import zipfile


spec = importlib.util.spec_from_file_location("mpc_package", Path(__file__).with_name("package-mpc.py"))
package = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package)


def header(arch):
    data = bytearray(64)
    data[:6] = b"\x7fELF\x01\x01" if arch == "arm32" else b"\x7fELF\x02\x01"
    data[16] = 3
    data[18] = 40 if arch == "arm32" else 183
    if arch == "arm32":
        data[37] = 4  # EF_ARM_ABI_FLOAT_HARD
    return data


class TestPackage(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.dist = self.root / "dist"
        self.tui = {}
        fonts = self.root / "shell-mpc/overlay/fonts"
        fonts.mkdir(parents=True)
        (fonts / "OFL.txt").write_bytes(b"font licence")
        for arch in ("arm32", "arm64"):
            build = self.root / arch
            build.mkdir()
            (build / "synthyboyeq_mpc.so").write_bytes(header(arch))
            (build / f"synthyboyeq-overlay-gpu-{arch}").write_bytes(header(arch))
        self.params = self.root / "params.json"
        ids = (package.ROOT / "platform/MPC/SDKAdapter/params.lock").read_text().splitlines()
        major, minor, patch_version = map(int, (package.ROOT / "VERSION").read_text().split("."))
        self.params.write_text(json.dumps({"version": major*10000 + minor*100 + patch_version,
                                           "params": [{"index": i, "id": None} for i in range(len(ids))]}))

    def stage(self, command, **kwargs):
        if "compile" in command:
            skins = Path(command[command.index("compile") + 2])
            skins.mkdir()
            (skins / "TUI.json").write_text(json.dumps(self.tui))
            (skins / "Q-Links.json").write_text("{}")
            return subprocess.CompletedProcess(command, 0)
        return subprocess.CompletedProcess(command, 0,
            "OK     file32: exports VSTPluginMain\nOK     file64: exports VSTPluginMain\n0 errors, 0 warnings\n")

    def build(self, *extra):
        with patch.object(package.subprocess, "run", side_effect=self.stage), contextlib.redirect_stdout(io.StringIO()):
            package.main(["both", str(self.root), str(self.root), str(self.root), str(self.dist), str(self.params), *extra])

    def test_combined_archive(self):
        self.build()
        with zipfile.ZipFile(next(self.dist.glob("*-mpc-xl-key61-ARM64-ARM32-test.zip"))) as z:
            folder = "SynthyBoy - VST - SynthyBoyEQ/"
            manifest = json.loads(z.read(folder + "plugin.json"))
            self.assertNotIn("build", manifest)
            self.assertRegex(manifest["version"], r"^\d+\.\d+\.\d+$")
            for arch, key in (("arm32", "file32"), ("arm64", "file64")):
                self.assertEqual(manifest[key], f"VST/synthyboyeq-{arch}.so")
                for path in (manifest[key], f"VST/synthyboyeq-overlay-gpu-{arch}"):
                    self.assertEqual(z.read(folder + path), header(arch))
                    self.assertEqual(z.getinfo(folder + path).external_attr >> 16 & 0o777, 0o755)
            self.assertEqual(z.namelist().count(folder + "Plugin Skins/TUI.json"), 1)
            icon_src = package.ROOT / "skin/browser_images/trackedit.png"
            if icon_src.is_file():
                from PIL import Image
                icon_bytes = z.read(folder + "Plugin Skins/browser_images/trackedit.png")
                with Image.open(io.BytesIO(icon_bytes)) as img:
                    self.assertEqual((img.size, img.mode), ((64, 64), "RGBA"))
            for name in ("LICENSE", "NOTICE", "THIRD_PARTY.md"):
                self.assertEqual(z.read(folder + name), (package.ROOT / name).read_bytes())
            self.assertEqual(z.read(folder + "OFL.txt"), b"font licence")

    def test_archive_ignores_staging_times(self):
        def stage_at(timestamp):
            def stage(command, **kwargs):
                result = real_stage(command, **kwargs)
                if "compile" in command:
                    skins = Path(command[command.index("compile") + 2])
                    for file in skins.iterdir():
                        os.utime(file, (timestamp, timestamp))
                return result
            return stage

        real_stage = self.stage
        with patch.object(self, "stage", side_effect=stage_at(1_600_000_000)):
            self.build()
        archive, = self.dist.glob("*.zip")
        first = archive.read_bytes()
        with patch.object(self, "stage", side_effect=stage_at(1_700_000_000)):
            self.build()
        self.assertEqual(archive.read_bytes(), first)

    def test_check_does_not_create_output(self):
        self.build("--check")
        self.assertFalse(self.dist.exists())

    def test_compiled_button_tokens_and_ranges(self):
        data = {}
        self.tui = {"pageData": {"componentsData": [{"componentData": {"type": "Button", "data": data}}]}}
        for step, count in ((1, 1), (0, 3), (2, 3)):
            data.update(buttonId=step, numButtonsInGroup=count)
            self.build("--check")
        for step, count in ((0, 1), (-1, 2), (3, 3), (0, 0), (1.0, 3), (1, 3.0), (True, 1), (1, True)):
            data.update(buttonId=step, numButtonsInGroup=count)
            with self.subTest(step=step, count=count), self.assertRaisesRegex(ValueError, "buttonId"):
                self.build()
        self.assertFalse(self.dist.exists())

    def test_width_tokens_are_component_specific(self):
        for kind in ("Envelope", "EnvelopeOverlay", "HaloDisplay"):
            for field in ("lineWidth", "handleLineWidth", "handleLineWidthOnPressed"):
                if kind == "HaloDisplay" and field != "lineWidth":
                    continue
                component = {"type": kind, "data": {field: 5}}
                package.check_component({"componentData": component})
                for bad in (5.0, True):
                    component["data"][field] = bad
                    with self.subTest(kind=kind, field=field, bad=bad), self.assertRaisesRegex(ValueError, field):
                        package.check_component({"componentData": component})
        package.check_component({"componentData": {"type": "Plotter", "data": {"lineWidth": 5.0}}})

    def test_host_dump_requires_integer_tokens(self):
        dump = json.loads(self.params.read_text())
        for value in (float(dump["version"]), True):
            self.params.write_text(json.dumps(dict(dump, version=value)))
            with self.assertRaisesRegex(ValueError, "version"):
                self.build()
        for value in (0.0, False):
            dump["params"][0]["index"] = value
            self.params.write_text(json.dumps(dump))
            with self.assertRaisesRegex(ValueError, "index 0"):
                self.build()

    def test_wrong_abi_or_missing_helper(self):
        helper = self.root / "arm32/synthyboyeq-overlay-gpu-arm32"
        soft = header("arm32")
        soft[37] = 2
        for data in (soft, header("arm64"), b"\x7fELF"):
            helper.write_bytes(data)
            with self.assertRaises(ValueError):
                self.build()
        helper.unlink()
        with self.assertRaises(ValueError):
            self.build()
        self.assertFalse(self.dist.exists())

    def test_missing_stale_or_reordered_host_dump(self):
        dump = json.loads(self.params.read_text())
        for corrupt in (dict(dump, version=-1), dict(dump, params=[]),
                        dict(dump, params=list(reversed(dump["params"])))):
            self.params.write_text(json.dumps(corrupt))
            with self.assertRaises(ValueError):
                self.build()
        self.params.unlink()
        with self.assertRaises(FileNotFoundError):
            self.build()

    def test_only_single_target_may_omit_the_other_architecture(self):
        message = "ERROR  plugin.json is missing required keys: file32\nOK     file64: exports VSTPluginMain\n"
        single = subprocess.CompletedProcess([], 1, message + "1 error, 0 warnings\n")
        package.validate_sdk(single, ("arm64",))
        for arches in (("arm32", "arm64"), ("arm32",)):
            with self.assertRaises(RuntimeError):
                package.validate_sdk(single, arches)
        for report in (message, message + "Traceback", message + "ERROR  extra\n2 errors, 0 warnings"):
            with self.assertRaises(RuntimeError):
                package.validate_sdk(subprocess.CompletedProcess([], 1, report), ("arm64",))

    def test_incomplete_sdk_check_fails(self):
        for result, report in ((0, ""), (0, "0 errors, 0 warnings"),
                               (2, "OK     file32: exports VSTPluginMain\nOK     file64: exports VSTPluginMain\n0 errors, 0 warnings")):
            with self.assertRaises(RuntimeError):
                package.validate_sdk(subprocess.CompletedProcess([], result, report), ("arm64", "arm32"))


    def test_release_archive(self):
        self.build("--release")
        version = (package.ROOT / "VERSION").read_text().strip()
        archive = next(self.dist.glob("*-mpc-xl-key61-ARM64-ARM32.zip"))
        self.assertFalse(archive.name.endswith("-test.zip"))
        with zipfile.ZipFile(archive) as z:
            install_txt = z.read("INSTALL.txt").decode()
            self.assertIn("release build", install_txt)
            self.assertNotIn("hardware validation build", install_txt)
            version_xml = z.read("SynthyBoy - VST - SynthyBoyEQ/version.xml").decode()
            self.assertIn(f"<version>{version}.0</version>", version_xml)
            self.assertIn("<uiversion>0.1.0.0</uiversion>", version_xml)


if __name__ == "__main__":
    unittest.main()

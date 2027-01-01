#!/usr/bin/env python3
"""Build a test-only MPC install archive from the pinned build outputs.

usage: package-mpc.py ARCH BUILD_DIR MPCKIT_DIR SDK_DIR DIST_DIR PARAMS_JSON

Use both for a complete package from BUILD_DIR/{arm64,arm32}. Single-device
arm64 (XL) or arm32 (Key 61) builds take binaries directly from BUILD_DIR.
Pass --check to validate the staged files without writing an archive.
"""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
# ELF class, e_machine, manifest key, device name
ARCHS = {"arm64": (2, 183, "file64", "xl"), "arm32": (1, 40, "file32", "key61")}


def binary(build, name, arch):
    elf_class, machine = ARCHS[arch][:2]
    matches = list(build.rglob(name))
    if len(matches) != 1:
        raise ValueError(f"Expected exactly one {name}: {matches}")
    path = matches[0]
    with path.open("rb") as stream:
        header = stream.read(64)
    if (len(header) != 64 or header[:4] != b"\x7fELF" or header[4] != elf_class
            or header[5] != 1 or int.from_bytes(header[18:20], "little") != machine):
        raise ValueError(f"Not a little-endian {arch} ELF: {path}")
    if arch == "arm32" and not int.from_bytes(header[36:40], "little") & 0x400:
        raise ValueError(f"Expected an ARM hard-float binary: {path}")
    kind = int.from_bytes(header[16:18], "little")
    if kind not in ((3,) if name.endswith(".so") else (2, 3)):
        raise ValueError(f"Unexpected ELF type {kind}: {path}")
    return path


def verify_parameters(params, version):
    # The SDK warns and skips comparisons if the dump is absent. Never ship
    # a skin checked against a missing or outdated host parameter table.
    dump = json.loads(params.read_text())
    ids = (ROOT / "platform/MPC/SDKAdapter/params.lock").read_text().splitlines()
    major, minor, patch = map(int, version.split("."))
    if type(dump.get("version")) is not int or dump["version"] != major * 10000 + minor * 100 + patch:
        raise ValueError("Host parameter dump version differs from VERSION")
    rows = dump.get("params")
    if not isinstance(rows, list) or len(rows) != len(ids):
        raise ValueError("Host parameter count differs from params.lock")
    for index, row in enumerate(rows):
        if (not isinstance(row, dict) or type(row.get("index")) is not int
                or row["index"] != index or row.get("id") not in (None, ids[index])):
            raise ValueError(f"Parameter mismatch at index {index}")


def check_component(entry):
    """JSON object hook for nested TUI definitions. The host distinguishes 1, 1.0 and true."""
    component = entry.get("componentData")
    if not isinstance(component, dict):
        return entry
    kind, data = component.get("type"), component.get("data")
    if kind not in ("Button", "Envelope", "EnvelopeOverlay", "HaloDisplay"):
        return entry
    label = f"{kind} {component.get('name', '')!r}"
    if not isinstance(data, dict):
        raise ValueError(f"{label} needs component data")
    if kind == "Button":
        step, count = data.get("buttonId"), data.get("numButtonsInGroup")
        if not (type(step) is int and type(count) is int and
                ((count == 1 and step == 1) or (count > 1 and 0 <= step < count))):
            raise ValueError(f"{label} has invalid buttonId {step!r} for numButtonsInGroup {count!r}")
    else:
        fields = ("lineWidth",) if kind == "HaloDisplay" else ("lineWidth", "handleLineWidth", "handleLineWidthOnPressed")
        for field in fields:
            if field in data and type(data[field]) is not int:
                raise ValueError(f"{label} requires a JSON integer for {field}, got {data[field]!r}")
    return entry


def validate_sdk(check, arches):
    # A single-device test build omits precisely one architecture. Only
    # accept that specific diagnostic with a complete validator summary.
    errors = [line.strip() for line in check.stdout.splitlines() if line.startswith("ERROR")]
    missing = [key for arch, (_, _, key, _) in ARCHS.items() if arch not in arches]
    expected = [f"ERROR  plugin.json is missing required keys: {key}" for key in missing]
    summary = re.search(r"^(\d+) errors?, \d+ warnings?\s*\Z", check.stdout, re.M)
    if (not summary or int(summary.group(1)) != len(errors)
            or errors != expected or check.returncode != int(bool(expected))):
        raise RuntimeError("SDK validation failed or ended prematurely")
    for arch in arches:
        if f"{ARCHS[arch][2]}: exports VSTPluginMain" not in check.stdout:
            raise RuntimeError(f"SDK did not verify {arch} plugin exports")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("arch", choices=(*ARCHS, "both"))
    for name in ("build", "kit", "sdk", "dist", "params"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--check", action="store_true", help="validate without writing the archive")
    parser.add_argument("--release", action="store_true", help="build a release archive without -test suffix")
    args = parser.parse_args(argv)
    arches = tuple(ARCHS) if args.arch == "both" else (args.arch,)
    version = (ROOT / "VERSION").read_text().strip()
    verify_parameters(args.params, version)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp) / "SynthyBoy - VST - SynthyBoyEQ"
        vst = folder / "VST"
        vst.mkdir(parents=True)
        manifest = {"name": "SynthyBoyEQ", "manufacturer": "SynthyBoy", "uid": "SBEQ",
                    "format": "vst2", "kind": "effect", "numInputs": 2, "numOutputs": 2,
                    "version": version, "description": "Parametric and dynamic EQ for MPC"}
        for arch in arches:
            build = args.build / arch if args.arch == "both" else args.build
            plugin = f"synthyboyeq-{arch}.so"
            helper = f"synthyboyeq-overlay-gpu-{arch}"
            for name, target in (("synthyboyeq_mpc.so", plugin), (helper, helper)):
                shutil.copyfile(binary(build, name, arch), vst / target)
                (vst / target).chmod(0o755)
            manifest[ARCHS[arch][2]] = f"VST/{plugin}"

        for name in ("LICENSE", "NOTICE", "THIRD_PARTY.md"):
            shutil.copyfile(ROOT / name, folder / name)
        shutil.copyfile(args.kit / "shell-mpc/overlay/fonts/OFL.txt", folder / "OFL.txt")
        skins = folder / "Plugin Skins"
        subprocess.run([sys.executable, "-B", str(args.kit / "util/skine_editor/skin_layout.py"),
                        "compile", str(ROOT / "skin"), str(skins), "--format", "modular"], check=True)
        browser_images = ROOT / "skin" / "browser_images"
        if browser_images.is_dir():
            shutil.copytree(browser_images, skins / "browser_images", dirs_exist_ok=True)
        for name in ("TUI.json", "Q-Links.json"):
            if not (skins / name).is_file():
                raise RuntimeError(f"Missing compiled skin file: {name}")
        json.loads((skins / "TUI.json").read_text(), object_hook=check_component)
        (folder / "plugin.json").write_text(json.dumps(manifest, indent=2) + "\n")
        # The version of the MPC's scripted UI, not of the plugin. The host does not load a plugin with a higher one.
        uiversion = "0.1.0.0"
        (folder / "version.xml").write_text(f'<?xml version="1.0" encoding="utf-8"?>\n<plugincontent>\n    <version>{version}.0</version>\n    <uiversion>{uiversion}</uiversion>\n</plugincontent>\n')
        check = subprocess.run([sys.executable, "-B", str(args.sdk / "tools/validate.py"), str(folder),
                                "--params", str(args.params)], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        print(check.stdout)
        validate_sdk(check, arches)
        if args.check:
            return

        label = "-".join(arches).upper()
        device = "-".join(ARCHS[arch][3] for arch in arches)
        args.dist.mkdir(parents=True, exist_ok=True)
        suffix = "" if args.release else "-test"
        archive = args.dist / f"SynthyBoyEQ-{version}-mpc-{device}-{label}{suffix}.zip"
        # Write on the destination filesystem so a failed ZIP never replaces
        # a previous successful package with a partial one.
        with tempfile.TemporaryDirectory(dir=args.dist) as staging:
            pending = Path(staging) / archive.name
            with zipfile.ZipFile(pending, "w", zipfile.ZIP_DEFLATED) as z:
                # Fixed ZIP metadata keeps identical inputs byte-for-byte reproducible.
                for file in sorted(folder.rglob("*")):
                    if file.is_file():
                        entry = zipfile.ZipInfo(file.relative_to(folder.parent).as_posix())
                        entry.create_system = 3  # Unix file modes, including the GPU helper's execute bits
                        entry.external_attr = (0o100755 if file.parent == vst else 0o100644) << 16
                        entry.compress_type = zipfile.ZIP_DEFLATED
                        with file.open("rb") as source, z.open(entry, "w") as target:
                            shutil.copyfileobj(source, target)
                instructions = zipfile.ZipInfo("INSTALL.txt")
                instructions.create_system = 3
                instructions.external_attr = 0o100644 << 16
                instructions.compress_type = zipfile.ZIP_DEFLATED
                install_header = f"{label} release build." if args.release else f"{label} hardware validation build."
                z.writestr(instructions, f"{install_header} Back up your MPC projects. To update, restart the MPC and replace the plugin folder before opening a project: writing over a plugin that is in use crashes the MPC. Extract the plugin folder into VST2 Plugins on the drive. Enable external plugins in MPC preferences. Remove the folder to uninstall. Not validated on every model.\n")
            pending.replace(archive)
        print(archive)


if __name__ == "__main__":
    main()

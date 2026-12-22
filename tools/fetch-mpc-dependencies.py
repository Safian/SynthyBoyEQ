#!/usr/bin/env python3
"""Fetch exact MPC build dependencies into separate checkout directories."""
import json
import subprocess
import sys
from pathlib import Path

def checkout(pin_path, destination):
    pin = json.loads(pin_path.read_text())
    destination = Path(destination)
    if not (destination / ".git").is_dir():
        subprocess.run(["git", "init", str(destination)], check=True)
    subprocess.run(["git", "-C", str(destination), "fetch", "--depth=1", pin["repository"], pin["commit"]], check=True)
    subprocess.run(["git", "-C", str(destination), "checkout", "--detach", "FETCH_HEAD"], check=True)
    actual = subprocess.check_output(["git", "-C", str(destination), "rev-parse", "HEAD"], text=True).strip()
    if actual != pin["commit"]:
        raise RuntimeError(f"Unexpected revision: {actual}")

if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: fetch-mpc-dependencies.py SDK_DIR MPCKIT_DIR")
    root = Path(__file__).resolve().parents[1] / "platform/MPC/SDKAdapter"
    checkout(root / "sdk-pin.json", sys.argv[1])
    checkout(root / "mpckit-pin.json", sys.argv[2])

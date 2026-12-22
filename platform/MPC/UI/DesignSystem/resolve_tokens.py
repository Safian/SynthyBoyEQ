"""Read the pinned upstream style through its public loader, without copying tokens."""
import importlib
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent

def open_style(upstream, *, allow_reuse=False):
    if not allow_reuse:
        raise ValueError("Explicit upstream reuse approval required")
    upstream = Path(upstream).resolve(strict=True)
    spec = json.loads((HERE / "tokens.json").read_text())
    pin = json.loads((HERE / spec["upstream"]["pin"]).read_text())
    actual = subprocess.check_output(["git", "-C", str(upstream), "rev-parse", "HEAD"], text=True).strip()
    if actual != pin["commit"]:
        raise ValueError(f"Unexpected upstream commit: {actual}")
    if subprocess.check_output(["git", "-C", str(upstream), "status", "--porcelain", "--untracked-files=all"], text=True).strip():
        raise ValueError("Upstream checkout must be clean")
    for path in spec["upstream"].values():
        if path != spec["upstream"]["pin"] and not (upstream / path).is_file():
            raise ValueError(f"Missing upstream style source: {path}")
    if any(n == "components" or n.startswith("components.") for n in sys.modules):
        raise RuntimeError("Run generation in a fresh Python process")
    sys.path.insert(0, str(upstream))
    style = importlib.import_module("components.style")
    if Path(style.__file__).resolve() != upstream / spec["upstream"]["loader"]:
        raise RuntimeError("Unexpected upstream style module")
    values = {key: style.size(token) for key, token in spec["native"].items()}
    if any(type(v) is not int or v <= 0 for v in values.values()):
        raise ValueError("Invalid native geometry token")
    return style, values

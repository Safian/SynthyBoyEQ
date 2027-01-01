#!/usr/bin/env python3
"""Run the pinned MPC SDK simulator with the adapter's chunk-reset contract."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PARAMETERS = ROOT / "platform/MPC/SDKAdapter/params.lock"
# Momentary parameters intentionally clear on chunk load. The SDK ABI CTest
# separately checks persisted values, immediate command suppression and reset.
RESET_FIELDS = frozenset({
    "selected_solo", "sidechain_listen", "spectral_delta", "out_delta", "out_autoGainCapture", "view_sketch",
    "match_capture_source", "match_capture_reference", "match_generate",
    "match_apply", "match_clear",
})
CHUNK_SECTION = "== Check 3: state round-trip (effGetChunk -> randomise -> effSetChunk) =="


def only_expected_resets(report, ids):
    mismatches = set()
    expected_count = None
    section = None
    footer = None
    for line in report.splitlines():
        if line.startswith("== "):
            section = line
        if line.startswith("Result:"):
            footer = re.fullmatch(r"Result: FAIL  \(\d+ passed, \d+ warnings, (\d+) failures\)", line)
        if not line.startswith("FAIL"):
            continue
        if section != CHUNK_SECTION or expected_count is not None:
            return False
        aggregate = re.fullmatch(r"FAIL  state round-trip: (\d+) parameter\(s\) did not come back from the saved chunk", line)
        if aggregate:
            expected_count = int(aggregate[1])
            continue
        reset = re.fullmatch(r'FAIL  param (\d+) "[^"]+": saved (\d+\.\d+) but after effSetChunk it is 0\.00000 \("[^"]*"\)', line)
        if not reset:
            return False
        index = int(reset[1])
        if index >= len(ids) or index in mismatches or float(reset[2]) <= 0:
            return False
        if not (ids[index].startswith("act_") or ids[index] in RESET_FIELDS):
            return False
        mismatches.add(index)
    return (bool(mismatches) and len(mismatches) == expected_count and
            footer is not None and int(footer[1]) == expected_count + 1)


def main(args):
    if len(args) < 2:
        print("Usage: test-mpc-host-sim.py SIMULATOR PLUGIN [test options]", file=sys.stderr)
        return 2
    sim, plugin, *options = args
    result = subprocess.run([sim, plugin, "test", *options], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    print(result.stdout, end="")
    if result.returncode == 0:
        return 0
    if result.returncode == 1 and only_expected_resets(result.stdout, PARAMETERS.read_text().splitlines()):
        print("Qualified: only serialized momentary parameters intentionally reset during chunk load.")
        return 0
    return result.returncode if result.returncode > 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

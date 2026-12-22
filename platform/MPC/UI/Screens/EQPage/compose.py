#!/usr/bin/env python3
"""Compose an EQ page from generated native fragments; not an MPC skin."""
import copy
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from screen_contracts import contracts as _contracts, extent, layout, export_layout

def contracts():
    return _contracts("EQPage")

def compose(fragments, canvas=(1280, 628), gap=12):
    rows = [
        [("Filter", "selector", "ParametricEQ", "filterType"),
         ("Routing", "selector", "StereoProcessing", "placement"),
         ("Add band", "action", "Interaction", "addBand")],
        [("Frequency", "dial", "ParametricEQ", "frequencyHz"),
         ("Gain", "bipolar", "ParametricEQ", "gainDb"),
         ("Q", "dial", "ParametricEQ", "q"),
         ("Slope", "dial", "FractionalSlope", "slopeDbPerOct")],
        [("Enable", "toggle", "ParametricEQ", "enabled"),
         ("Solo", "toggle", "ParametricEQ", "solo"),
         ("Cut mode", "selector", "FractionalSlope", "cutMode")],
    ]
    result = layout("EQPage", fragments, rows, ["EQCurveDisplay", "SpectrumDisplay"], canvas, gap)
    result["status"] = "unbound layout preview; not a skin"
    result["fragments"] = {kind: copy.deepcopy(fragments[kind]) for kind in sorted({c["fragment"] for c in result["controls"]})}
    return result

if __name__ == "__main__":
    export_layout(compose, __doc__)

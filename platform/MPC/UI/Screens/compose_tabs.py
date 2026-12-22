#!/usr/bin/env python3
"""Compose five screen layouts from native gallery fragments and owned contracts.

This is a diagnostic layout export, not an MPC skin or a host registration.
"""
import importlib.util
from pathlib import Path

HERE = Path(__file__).resolve().parent
from screen_contracts import TABS, layout, export_layout

def load_eq():
    spec = importlib.util.spec_from_file_location("eq_page", HERE / "EQPage" / "compose.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

# These tables describe presentation only. Values, ranges and defaults remain
# in the parameter owners' files.
def compose_tabs(fragments):
    eq=load_eq()
    pages={"EQ":eq.compose(fragments)}
    pages["DYNAMIC"]=layout("DynamicPage",fragments,[
        [("Threshold","bipolar","DynamicsGainComputer","thresholdDb"),
         ("Range","bipolar","DynamicEQ","rangeDb"),
         ("Attack","dial","EnvelopeFollower","attackMs"),
         ("Release","dial","EnvelopeFollower","releaseMs")],
        [("Enable","toggle","DynamicEQ","enabled"),
         ("Sidechain","selector","SidechainDetector","source")]],
        ["EQCurveDisplay"])
    pages["ANALYZER"]=layout("AnalyzerPage",fragments,[
        [("FFT size","selector","SpectrumAnalyzer","fftSize"),
         ("Source","selector","SpectrumAnalyzer","source"),
         ("Smoothing","dial","SpectrumAnalyzer","smoothing"),
         ("Freeze","toggle","SpectrumAnalyzer","freeze")]],
        ["SpectrumDisplay"])
    pages["STEREO"]=layout("StereoPage",fragments,[
        [("Width","dial","StereoWidth","width"),
         ("Balance","bipolar","StereoBalance","balance"),
         ("Mid","bipolar","StereoWidth","midGainDb"),
         ("Side","bipolar","StereoWidth","sideGainDb")],
        [("Mono","toggle","StereoWidth","mono")]],
        ["GoniometerDisplay"])
    pages["OUTPUT"]=layout("OutputPage",fragments,[
        [("Input","bipolar","OutputProcessing","inputGainDb"),
         ("Output","bipolar","OutputProcessing","outputGainDb"),
         ("Gain scale","dial","ParametricEQ","gainScale"),
         ("Balance","bipolar","StereoBalance","balance")],
        [("Bypass","toggle","OutputProcessing","bypass"),
         ("Auto gain","toggle","AutoGain","enabled")]],
        [])
    pages["EQ"].pop("fragments")
    return {"status":"unbound diagnostic layouts","tabs":list(TABS),"pages":pages,
            "fragments":fragments}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fragments",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    result=compose_tabs(json.loads(args.fragments.read_text()))
    with args.output.open("x") as stream:
        json.dump(result,stream,indent=2)
        stream.write("\n")

if __name__=="__main__":
    main()

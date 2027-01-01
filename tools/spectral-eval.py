#!/usr/bin/env python3
"""Compare choices of knee, detector band width and adaptive margin of SpectralDynamics on real audio with a known resonance.

usage: tools/spectral-eval.py BUILD_DIR WAV...   (BUILD_DIR: a host build, for the generated parameter headers; files: 16-32 bit PCM at any rate)
Every file is taken clean and with a +12 dB, Q 16 resonance at 400 Hz, 1.1, 2.9 and 5.2 kHz, where the sound has energy. For each variant:
  removed     how much of the resonance goes: level fall at the resonance in the resonant sound minus the fall at the same place in the clean sound
  collateral  mean absolute change of the 1/3-octave levels of the clean sound (what the stage does although nothing is wrong)
Both are means over files. A better variant removes more at the same collateral.
"""
import itertools, re, subprocess, sys, tempfile, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
CODE = """#include <SpectralDynamics/SpectralDynamics.h>
#include <cstdio>
using namespace synthyboy::dsp;
int main(int,char** a){double fs=atof(a[1]);SpectralConfig c;c.rangeDb=-12;c.ratio=atof(a[2]);c.autoThreshold=true;SpectralDynamics s(2048,fs);if(!s.configure(c))return 1;
 float v;while(std::fread(&v,4,1,stdin)==1){const float y=float(s.process(v));std::fwrite(&y,4,1,stdout);}return 0;}
"""

def read(path):
    with wave.open(str(path)) as w:
        n, width, fs, raw = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.readframes(w.getnframes())
    if width == 2: x = np.frombuffer(raw, "<i2") / 32768.
    elif width == 3: x = (np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32) @ np.array([1, 256, 65536]) << 8 >> 8) / 8388608.
    else: x = np.frombuffer(raw, "<i4") / 2147483648.
    x = x.reshape(-1, n).mean(1)[:6 * fs]
    return fs, x * .25 / max(1e-9, np.abs(x).max())

def levels(x, fs, centres, half):
    p, f = np.abs(np.fft.rfft(x)) ** 2, np.fft.rfftfreq(len(x), 1 / fs)
    return np.array([10 * np.log10(p[(f >= c * 2 ** -half) & (f < c * 2 ** half)].sum() + 1e-12) for c in centres])

def bell(x, fs, hz, db=12., q=16.):
    f = np.maximum(np.fft.rfftfreq(len(x), 1 / fs), 1e-3); s = 1j * f / hz; a = 10 ** (db / 40)
    return np.fft.irfft(np.fft.rfft(x) * (s * s + s * a / q + 1) / (s * s + s / (a * q) + 1), len(x))

def main():
    if len(sys.argv) < 3 or sys.argv[1] in ("-h", "--help"): sys.exit(__doc__)
    build = Path(sys.argv[1]); header = next(build.rglob("generated/SpectralDynamics/ParameterContract.h")); text = header.read_text()
    generated = {h.parents[1] for h in build.rglob("generated/*/ParameterContract.h")} - {header.parents[1]}
    sounds = [read(p) for p in sys.argv[2:]]; thirds = 1000 * 2 ** (np.arange(-12, 13) / 3)
    cases = []
    for fs, x in sounds:
        l = levels(x, fs, thirds, 1 / 6)
        cases.append((fs, x, l, [(hz, bell(x, fs, hz)) for hz in (400, 1100, 2900, 5200) if levels(x, fs, [hz], 1 / 6)[0] > l.max() - 40]))
    names = {"knee": "kneeDb", "band": "thresholdDb_bandOctaves", "margin": "autoThreshold_marginDb"}
    variants = [dict(knee=6., band=1 / 6, margin=m) for m in (3., 6., 9., 12.)] + [dict(knee=k, band=1 / 6, margin=m) for k in (.01, 12.) for m in (3., 6., 9.)] + \
               [dict(knee=6., band=b, margin=m) for b in (1 / 12, 1 / 3) for m in (3., 6., 9.)]
    def run(v):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp); (t / "SpectralDynamics").mkdir(); out = text
            for k, n in names.items():
                out, count = re.subn(rf"(\b{n}\s*=\s*)[^;,]+", rf"\g<1>{v[k]!r}", out); assert count == 1, n
            (t / "SpectralDynamics/ParameterContract.h").write_text(out); (t / "m.cpp").write_text(CODE)
            subprocess.run(["c++", "-std=c++17", "-O2", f"-I{t}", *(f"-I{g}" for g in generated), *(f"-I{m}" for m in ROOT.glob("modules/*/include")), str(t / "m.cpp"), "-o", str(t / "m")], check=True)
            def stage(x, fs):
                y = np.frombuffer(subprocess.run([t / "m", str(fs), "4"], input=np.r_[x, np.zeros(2048)].astype("<f4").tobytes(), capture_output=True, check=True).stdout, "<f4")
                return y[2048:]
            removed, collateral = [], []
            for fs, x, l, resonant in cases:
                clean = stage(x, fs); use = l > l.max() - 40
                collateral.append(np.abs(levels(clean, fs, thirds, 1 / 6) - l)[use].mean())
                for hz, r in resonant:
                    at = lambda y: levels(y, fs, [hz], 1 / 24)[0]
                    removed.append((at(r) - at(stage(r, fs))) - (at(x) - at(clean)))
            return v, np.mean(removed), np.mean(collateral)
    print(f"{len(cases)} sounds, {sum(len(c[3]) for c in cases)} resonances\nknee  band   margin  removed  collateral")
    with ThreadPoolExecutor(4) as pool:
        for v, r, c in pool.map(run, variants):
            print(f"{v['knee']:4.0f}  1/{1 / v['band']:<3.0f}  {v['margin']:4.0f}  {r:7.2f}  {c:7.2f}")

if __name__ == "__main__":
    main()

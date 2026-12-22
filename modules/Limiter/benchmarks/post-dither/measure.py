"""Measure the actual EQEngine output with independent intersample peak meters."""
import argparse
from array import array
import itertools
import json
import re
import subprocess


def measure_ffmpeg(audio, rate):
    readback = subprocess.run(
        ["ffmpeg", "-hide_banner", "-nostats", "-f", "f32le", "-ar", str(rate),
         "-ac", "2", "-i", "-", "-af", "loudnorm=print_format=json", "-f", "null", "-"],
        input=audio, capture_output=True, check=True,
    )
    summary = json.loads(re.search(rb'\{[^{}]*"input_tp"[^{}]*\}', readback.stderr).group())
    return float(summary["input_tp"])


def measure_polyphase(audio, _rate):
    import numpy as np
    from scipy.signal import resample_poly

    pcm = np.frombuffer(audio, dtype="<f4").astype(np.float64).reshape(-1, 2)
    maximum = float(np.max(np.abs(resample_poly(pcm, 16, 1, axis=0))))
    return 20 * np.log10(maximum) if maximum else -np.inf


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer")
    parser.add_argument("--stress", action="store_true",
                        help="include zero/maximum lookahead, fast release and unlinked channels")
    parser.add_argument("--meter", choices=("ffmpeg", "polyphase"), default="ffmpeg")
    args = parser.parse_args()
    measure = measure_ffmpeg if args.meter == "ffmpeg" else measure_polyphase
    print("sample_rate,dither_bits,stimulus,lookahead_ms,release_ms,link,sample_peak,true_peak_dbtp")
    exceeded = False
    normal = [(stimulus, 1, 100, 1) for stimulus in range(3)]
    stress = list(itertools.product((2, 3, 4), (0, 20), (0, 100), (0, 1)))
    cases = normal + stress if args.stress else normal
    for rate, bits, (stimulus, lookahead, release, link) in itertools.product(
            (44100, 48000, 96000), (0, 16, 24), cases):
        audio = subprocess.check_output(
            [args.renderer, *map(str, (rate, bits, stimulus, lookahead, release, link))])
        pcm = array("f")
        pcm.frombytes(audio)
        sample_peak = max(max(pcm), -min(pcm))
        peak = measure(audio, rate)
        print(f"{rate},{bits},{stimulus},{lookahead},{release},{link},{sample_peak:.8f},{peak:.4f}", flush=True)
        if peak > -6.:
            exceeded = True
    if exceeded:
        raise SystemExit("An independently measured true peak exceeded the -6 dBTP fixture ceiling")


if __name__ == "__main__":
    main()

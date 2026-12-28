"""Measure the realized linear-phase cuts from EQEngine's impulse response."""
import itertools
import subprocess
import sys

import numpy as np


FFT_LENGTH = 131_072
CUTOFF = 4000


def crossing(frequencies, response, threshold):
    k = np.flatnonzero(response <= threshold)[0]
    if k == 0:
        raise ValueError(f"No pass band for {threshold=}")
    return frequencies[k - 1] + (frequencies[k] - frequencies[k - 1]) * (
        threshold - response[k - 1]
    ) / (response[k] - response[k - 1])


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: measure.py PATH_TO_RENDER_CUT_IMPULSE")
    print("sample_rate,taps,mode,direction,latency_samples,transition_hz,pre_energy_percent,"
          "pre_peak_relative_db,stop_peak_db")
    for rate, taps, mode, direction in itertools.product(
        (44100, 48000, 96000), (255, 511, 1023, 2047), range(3), range(2)
    ):
        raw = subprocess.check_output([sys.argv[1], str(rate), str(taps), str(mode), str(direction)])
        impulse = np.frombuffer(raw, dtype="<f4").astype(float)
        latency = (taps - 1) // 2
        if impulse.size != 2 * taps or not np.isfinite(impulse).all() or np.abs(impulse[taps:]).max() > 1e-9:
            raise ValueError("Unexpected EQEngine FIR impulse")
        frequencies = np.fft.rfftfreq(FFT_LENGTH, 1 / rate)
        magnitude = np.abs(np.fft.rfft(impulse, n=FFT_LENGTH))
        stop = magnitude[frequencies >= 2 * CUTOFF] if direction == 0 else magnitude[frequencies <= CUTOFF / 2]
        order = slice(None) if direction == 0 else slice(None, None, -1)
        high = crossing(frequencies[order], magnitude[order], .9)
        low = crossing(frequencies[order], magnitude[order], .1)
        pre = impulse[:latency]
        pre_energy = 100 * np.dot(pre, pre) / np.dot(impulse, impulse)
        pre_peak = 20 * np.log10(np.max(np.abs(pre)) / abs(impulse[latency]))
        stop_peak = 20 * np.log10(np.max(stop))
        print(f"{rate},{taps},{('9dB/oct','63dB/oct','Brickwall')[mode]},"
              f"{('High Cut','Low Cut')[direction]},{latency},{abs(high-low):.3f},"
              f"{pre_energy:.3f},{pre_peak:.3f},{stop_peak:.3f}")


if __name__ == "__main__":
    main()

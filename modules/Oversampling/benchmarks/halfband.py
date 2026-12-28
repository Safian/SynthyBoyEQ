"""Offline comparison of the former production FIR (up to 37f1096) and a cascaded 2x halfband comparison with a common cubic stimulus."""
import argparse

import numpy as np
from scipy.signal import upfirdn

RATE = 48_000
TAPS = tuple(range(17, 130, 8))
TONES = (3_000, 7_000, 9_000, 11_000, 13_000, 15_000, 17_000)
N = 2_400
PAD = 480
TIME = np.arange(N + 2 * PAD) / RATE
PROJECT = {hz: np.exp(-2j * np.pi * hz * TIME[PAD:PAD + N])
           for tone in TONES for hz in (tone, abs((3 * tone + RATE // 2) % RATE - RATE // 2))}
INPUT = {tone: .9 * np.sin(2 * np.pi * tone * TIME) for tone in TONES}


def fir(taps, cutoff):
    x = np.arange(taps) - taps // 2
    taps = 2 * cutoff * np.sinc(2 * cutoff * x) * np.blackman(taps)
    taps[np.abs(taps) < 1e-14] = 0
    return taps / np.sum(taps)


def cascade(stages, x, shape):
    for ratio, h in stages:
        x = upfirdn(ratio * h, x, up=ratio)
    x = shape(x)
    for ratio, h in reversed(stages):
        x = upfirdn(h, x, down=ratio)
    return x


def spectral_row(linear, cubic, tone):
    def magnitude(signal, hz):
        return 2 * np.abs(np.dot(signal[PAD:PAD + N], PROJECT[hz])) / N

    folded = abs((3 * tone + RATE // 2) % RATE - RATE // 2)
    alias = magnitude(cubic, folded) if tone > RATE / 6 else None
    return magnitude(linear, tone), magnitude(cubic, tone), alias


def measure(stages):
    rows = []
    for tone in TONES:
        x = INPUT[tone]
        linear = cascade(stages, x, lambda signal: signal)
        cubic = cascade(stages, x, lambda signal: signal ** 3)
        rows.append(spectral_row(linear, cubic, tone))
    return rows


def differences(candidate, baseline):
    passband = nonlinear = 0.
    alias = -np.inf
    for (linear, cubic, folded), (ref_linear, ref_cubic, ref_folded) in zip(candidate, baseline):
        passband = max(passband, abs(20 * np.log10(linear / ref_linear)))
        nonlinear = max(nonlinear, abs(20 * np.log10(cubic / ref_cubic)))
        if folded is not None:
            alias = max(alias, 20 * np.log10(max(folded, 1e-15) / max(ref_folded, 1e-15)))
    return passband, nonlinear, alias


def verify_streaming(path):
    frames = len(TIME)
    rows = np.loadtxt(path, delimiter=",")
    if rows.shape != (2 * len(TONES) * frames, 6) or not np.isfinite(rows).all():
        raise ValueError(f"Invalid streaming samples, shape: {rows.shape}")
    print("factor,max_sample_error,linear_delta_db,cubic_delta_db,worst_alias_delta_db")
    for factor in (2, 4):
        baseline = [(factor, fir(32 * factor + 1, .45 / factor))]
        halfband = [(2, fir(113, .25))] * (1 if factor == 2 else 2)
        references, candidates = [], []
        max_error = 0.
        for tone in TONES:
            samples = rows[(rows[:, 0] == factor) & (rows[:, 1] == tone), 2:]
            if samples.shape != (frames, 4):
                raise ValueError(f"Missing samples for {factor}x at {tone} Hz")
            for channels, stages in ((samples[:, :2], baseline), (samples[:, 2:], halfband)):
                for actual, shape in zip(channels.T, (lambda x: x, lambda x: x ** 3)):
                    expected = cascade(stages, INPUT[tone], shape)[:frames]
                    max_error = max(max_error, np.max(np.abs(actual - expected)))
            references.append(spectral_row(*samples[:, :2].T, tone))
            candidates.append(spectral_row(*samples[:, 2:].T, tone))
        linear, cubic, alias = differences(candidates, references)
        if not (max_error <= 2e-13 and max(linear, cubic) <= .1 and alias <= 1.):
            raise ValueError(f"Streaming mismatch at {factor}x: {max_error}, {linear}, {cubic}, {alias}")
        print(f"{factor},{max_error:.3g},{linear:.4f},{cubic:.4f},{alias:.4f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--streaming-render", help="compare the C++ --render CSV against the offline oracle")
    args = parser.parse_args()
    if args.streaming_render:
        verify_streaming(args.streaming_render)
        return
    print("factor,taps,linear_delta_db,cubic_delta_db,worst_alias_delta_db,matched")
    for factor in (2, 4):
        baseline = measure([(factor, fir(32 * factor + 1, .45 / factor))])
        for taps in TAPS:
            halfband = [(2, fir(taps, .25))] * (1 if factor == 2 else 2)
            result = differences(measure(halfband), baseline)
            matched = max(result[:2]) <= .1 and result[2] <= 1.
            print(f"{factor},{taps},{result[0]:.4f},{result[1]:.4f},{result[2]:.4f},{matched}")


if __name__ == "__main__":
    main()

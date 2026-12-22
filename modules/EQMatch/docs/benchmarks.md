# EQMatch — host fitter comparison

Darwin arm64, Apple Clang 21.0.0 (clang-2100.5.3.3), `-O3 -DNDEBUG -std=gnu++17`. The control-thread fixture calls `matchEQ` at 48 kHz with amount 1 on a precomputed grid. Times are the median of seven consecutive calls timed with `steady_clock`, including allocations and the first call, without separate warmup. The baseline uses the header from commit `78fb8c8`. The revised version uses [shelves and gain refinement](mathematics.md).

| Target | Points | Band limit | Baseline RMS (dB) | Revised RMS (dB) | Baseline ms | Revised ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Smooth | 64 | 12 | 0.393027 | 0.292184 | 21.52 | 9.33 |
| Oscillating | 64 | 12 | 4.299180 | 4.236270 | 22.24 | 19.39 |
| Three bands | 64 | 3 | 0.847835 | 0.085076 | 5.84 | 0.95 |
| Smooth | 128 | 12 | 0.467861 | 0.277887 | 92.93 | 32.93 |
| Oscillating | 128 | 12 | 4.302490 | 4.267620 | 92.64 | 78.69 |
| Three bands | 128 | 3 | 0.807398 | 0.029936 | 23.00 | 2.98 |

For point i = 0 … N−1, x = i / (N−1) and frequency = 20 × 1000^x Hz. Source level is 0 dB. The smooth reference is 4 sin(14x) − 2 sin(12x) + cos(34x) dB and the oscillating reference is 7 sin(130x) + 2 cos(32x) dB. The three-band reference uses the product of a +5 dB low shelf at 180 Hz, a −3 dB Bell at 900 Hz with Q = 2 and a +4 dB high shelf at 7100 Hz. Both shelves use Q = √0.5. See the [64-point regression](../tests/test.cpp).

The CPU clock and system load were uncontrolled. These medians describe synthetic host fits only. They do not establish worst-case execution time, MPC performance, audio callback cost or perceptual quality.

# ParametricEQ — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/ParametricEQ-build && cmake --build /tmp/ParametricEQ-build && ctest --test-dir /tmp/ParametricEQ-build --output-on-failure`. Further parameter sweeps, modulation, real-time timing and target tests remain open. See integration evidence.

0.1.6 tests cover scale raw-value retention, identity of a scaled-to-zero Bell, unchanged cut response, rejection of out-of-range scale and stale prepared coefficients, atomic bank rollback and unchanged-plan detection, design-only processing rejection, magnitude-only targets and the analog frequency mapping at Nyquist. See executed evidence.

Audition tests cover unity center gain with signed EQ gain ignored, Side projection, exact return to normal, invalid shape/disabled selection and transition rejection. Current host evidence.

The Release regression computes an impulse DFT directly for each of the ten filter modes at five frequencies from 31.25 Hz to 17 kHz and checks the rendered stereo response against the control model. It compares a 23-sample bank transition against the exact linear mix of two separately processed filter banks. At 48, 96 and 192 kHz, 256 gain/Q updates spaced 16 samples apart with 8-sample fades exercise finite output, channel independence and the analytic Bell center gain. Host-side numerical coverage supplements the existing split, audition, rejected edits and bank rollback checks. The rapid modulation listening check remains separate.

## Edit transitions

A +12 dB Bell at 50 Hz with Q 4 receives a 0.01 dB gain edit every 256 samples; its level must stay within 0.05 dB of the untouched filter, in Stereo and Mid placement. The end of a glide and a reset in the middle of one must be bit-identical to a freshly configured filter. A 10.9 kHz to 17 Hz Low Cut jump must stay below four times the input peak. The bank crossfade oracle uses an incompatible edit. Under a sine at the cutoff, a changed cut order must stay below 1.05 times the input. With a kept history the 6 to 12 dB/oct change reached +36.9 dB at 30 Hz. A repeated Solo plan must be bit-identical to an untouched one, and a 60 Hz, Q 8 Solo that moves by 0.05 Hz every 256 samples must keep 95% of its level.

Host probe at 44.1 kHz with 221-sample transitions, output peak over the louder steady level:

| Edit | Kept state, 95% / worst | Crossfade to a fresh filter, 95% / worst |
|---|---:|---:|
| Up to 0.33 octave, any gain and Q | 0.7 to 4.3 / 21.8 dB | 0.5 to 3.7 / 28.3 dB |
| 1 to 2 octaves | 5.9 to 10.7 / 32.5 dB | 0.7 to 3.1 / 24.2 dB |
| Any jump of the same type | 13.2 / 53.9 dB | 0.9 / 16.1 dB |

The rows group random filters with Q 0.1 to 40 and ±30 dB, from 15 Hz to 15 kHz in the first two rows and from 10 Hz to 20 kHz in the last. Slot edits on a device were not measured. Both tables were taken with moves and crossfades in a straight line; they now follow the [fade shape](../../ParameterSmoother/docs/mathematics.md) in the same time, and the tests above hold with it.

A Flat Tilt moves all its poles and zeros with the slope. 150 random edits per row at 44.1 kHz, pivots 20 Hz to 20 kHz moving by at most a third of an octave, sines of 20 Hz to 8 kHz:

| Slope change | Kept state, 95% / worst | Crossfade, 95% / worst |
|---|---:|---:|
| 1 dB/oct | 0.3 / 1.5 dB | 1.9 / 4.1 dB |
| 2 dB/oct | 1.5 / 3.3 dB | 1.4 / 4.0 dB |
| 4 dB/oct | 4.6 / 10.1 dB | 1.2 / 3.6 dB |
| 12 dB/oct | 52.3 / 69.3 dB | 0.0 / 2.7 dB |

Hence the limit of 2 dB/oct. The test turns a tilt of 6 dB/oct over in both directions while the pivot moves from 20 to 24 Hz; the output must stay below four times the input peak.

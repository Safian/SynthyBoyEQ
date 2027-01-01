# SpectralDynamics — verification

## Targeted checks

[Executable test](../tests/test.cpp):

- Idle reconstruction below −120 dB at 512 and 8192 points with overlap 2 and 4; impulse delay at several lengths.
- An offline direct DFT, an independent band-level and soft-knee calculation and overlap-add match every frame gain and output sample at 64 and 256 points, 44.1 and 96 kHz, overlap 2 and 4. At 2048 and 8192 points, where the window has ends without weight, the reference takes the complex FFT that its own test compares with the direct sum.
- Adaptive: a steady resonance stays within 1 dB for 10 s after silence, without a start-up burst; plain noise is left alone.
- The absolute threshold reads a tone and noise within 1 dB at 1024 and 8192 points.
- Density widens a cut at constant peak depth; the knee value at the threshold; Auto Range adds no attack and limits the depth on noise.
- Low and High edges; delta equals aligned dry minus processed; delta and bypass switch without a click.
- Non-finite and very large samples leave no lasting damage, mono and stereo.
- Stereo linking, external detector, automatic timing, gain conversion tables.

## Production acceptance

## Knee, band width and margin on real sounds

[spectral-eval.py](../../../tools/spectral-eval.py) ran on 2027-01-01 over 24 sounds (drums, voice, strings, bells, noise and synthesizers, 2 to 6 s each), clean and with a resonance of +12 dB and Q 16 at up to four places, 84 in all. Adaptive threshold, Range −12 dB, Ratio 4, 2048 points. *Removed* is how much more the stage takes at the resonance than at the same place of the clean sound. *Collateral* is the mean change of the 1/3-octave levels of the clean sound. Both in dB.

| Knee | Band | Margin 3 | Margin 6 | Margin 9 |
|---:|---:|---|---|---|
| 0 dB | 1/6 oct | 2.52 / 2.02 | 1.41 / 1.50 | 0.65 / 1.13 |
| **6 dB** | **1/6 oct** | 2.50 / 2.09 | **1.47 / 1.54** | 0.73 / 1.16 |
| 12 dB | 1/6 oct | 2.44 / 2.29 | 1.62 / 1.65 | 0.93 / 1.23 |
| 6 dB | 1/12 oct | 2.84 / 2.30 | 1.82 / 1.66 | 0.97 / 1.22 |
| 6 dB | 1/3 oct | 1.87 / 1.91 | 1.04 / 1.44 | 0.55 / 1.11 |

At equal collateral the knee makes no difference, a 1/3-octave band removes less, and a 1/12-octave band gains about 0.1 dB. The margin only trades one for the other. The values stay: knee 6 dB, 1/6 octave, margin 6 dB. This measures selectivity, not taste; nobody has judged it by ear yet.

See remaining tasks, [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish listening quality, target performance or real-time deadlines.

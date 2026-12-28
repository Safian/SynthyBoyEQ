# SpectralDynamics — verification

## Targeted checks

[Executable test](../tests/test.cpp):

- Idle reconstruction below −120 dB at 512 and 8192 points with overlap 2 and 4; impulse delay at several lengths.
- An offline direct DFT, an independent band-level and soft-knee calculation and overlap-add match every frame gain and output sample at 64 and 256 points, 44.1 and 96 kHz, overlap 2 and 4.
- Adaptive: a steady resonance stays within 1 dB for 10 s after silence, without a start-up burst; plain noise is left alone.
- The absolute threshold reads a tone and noise within 1 dB at 1024 and 8192 points.
- Density widens a cut at constant peak depth; the knee value at the threshold; Auto Range adds no attack and limits the depth on noise.
- Low and High edges; delta equals aligned dry minus processed; delta and bypass switch without a click.
- Non-finite and very large samples leave no lasting damage, mono and stereo.
- Stereo linking, external detector, automatic timing, gain conversion tables.

## Production acceptance

See remaining tasks, [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish listening quality, target performance or real-time deadlines.

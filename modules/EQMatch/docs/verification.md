# EQMatch — verification

## Targeted baseline checks

The one-band synthetic Bell residual must be below 1e-9 dB RMS. Both positive and negative low and high shelves must keep the correct filter type and yield residuals below 1e-8 dB RMS. The off-grid three-band target must fit below 0.1 dB RMS with the reported error matching the applied stereo cascade within 1e-9 dB. The tests reject duplicate frequencies, nonfinite levels and excessive capacity. They also cover zero amount, immediate and mid-search cancellation, and a subsequent clean retry.

[Executable test](../tests/test.cpp) · Executed host evidence.

## Production acceptance

See remaining tasks, [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

Capture tests check empty and invalid frame rejection, known mean-square and octave-neighborhood averages, and reset. See current evidence.

Band tests cover a one-bin resonance between grid points (it raises its band by more than 10 dB), the two-channel power mean, the absolute and relative gate in either order, and the limits: soft limit, range fade, band centres and gains inside the limits, level offset over the range only.

Uniform-grid adapter tests cover fractional-bin interpolation, Nyquist, too-low sample rate and invalid frames preserving capture count.

Session tests cover role changes, empty capture, duplicate timestamps, reset and comparison. The integration workflow test exercises actual engine tap and FFT callbacks, not a synthetic capture-only input.

File capture tests use in-memory RIFF fixtures with an odd-length padded chunk, PCM16/24 stereo selected-channel level ratio, truncation rollback, sample-rate/channel mismatch and active-session refusal. Current evidence.

A second mixed Bell and shelf fit uses 93 staggered points, a deterministic source floor of −95 ±6 dB and a ±0.04 dB perturbation on the reference. The recovered filter cascade is independently evaluated on the original clean 64-point grid. Its held-out RMS error was 0.0532644 dB on the Release host run against a 0.1 dB regression limit. Run `test_EQMatch --measure` to print the error. The fixture represents low but nonzero synthetic capture levels. Real-recording validation remains open.

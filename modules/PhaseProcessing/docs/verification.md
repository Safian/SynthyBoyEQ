# PhaseProcessing — verification

## Targeted checks

[Executable test](../tests/test.cpp):

- Unity target gives a delayed impulse within 1e-12, coefficients are exactly symmetric, a low-pass target passes DC and rejects Nyquist within 0.01, even lengths and invalid magnitudes are refused and keep the old filter.
- 255 to 16383 taps: the response of 1 + 0.5 cos(w) with its delay, within 8e-5 at 58 frequencies.
- Lengths 1 to 16383 around every partition boundary, in all three bases: every sample of the engine within 2e-5 of direct convolution, also after a reset in the middle of a block. The engine takes one sample per call, so the host block size cannot change the result.
- Exchange at four positions of the 512-sample block, 255 to 16383 taps, ramps shorter and longer than a block: the output is the old filter, then the linear ramp, then the new filter, each within 2e-6, and the ramp starts within 1024 samples (64 without a tail).
- Non-finite and very large input leaves no trace.

## Production acceptance

See remaining tasks, [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

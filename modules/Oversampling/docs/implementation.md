# Oversampling — baseline implementation

Stopped configuration selects 1x, 2x or 4x. Two normalized Blackman-windowed low-pass FIRs surround a caller-provided nonlinear operation. Ratio 1 is direct. Mono instances can be composed for stereo. Processing uses fixed arrays; invalid input is replaced by zero.

Interpolation stores the scaled base-rate history and packs the same FIR coefficients by phase. Each phase evaluates the taps corresponding to nonzero positions in the zero-stuffed stream. Decimation stores every nonlinear callback result and computes the FIR dot product at the retained phase. Mirrored fixed-size histories keep both dot products contiguous across wraparound. Callback order and filter delay follow the original interpolation and decimation model.

[Public API](../include/Oversampling/Oversampling.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

The halfband comparison and target benchmarks remain open. Near-Nyquist attenuation is intentional. Change the ratio while processing is stopped.

No optimality or hardware claim.

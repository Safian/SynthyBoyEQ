# PhaseProcessing — baseline implementation

LinearPhaseFIR builds a causal odd symmetric FIR from one-sided linear magnitudes including DC and Nyquist, using the existing [FFT](../../FFT/README.md). Stopped-only design; direct convolution has no processing allocation. The existing static IIR engine is the zero-latency path.

[Public API](../include/PhaseProcessing/PhaseProcessing.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

The mirror exposes the history as a contiguous span in tap order. With fewer than 511 taps, linear phase folds symmetric tap pairs and keeps the original center tap. The causal path evaluates each tap in order.

At 511 taps and above the first 64 taps run directly. Later groups of 64 taps use 128-point real FFTs and overlap-add. At the end of input block `b`, tail group `k` multiplies the spectrum of input block `b-k`. Its first half is consumed in output block `b+1` and its second half is carried into block `b+2`. This follows from the first tail tap's index of 64 and preserves the original coefficient response and sample delay. The FFT plan, stream spectra and buffers are allocated during configuration. Reset clears spectral history, overlap, time history and both ring positions. The full mirrored time history also lets very large finite API inputs use direct convolution without overflowing the spectrum.

## Remaining limitations

Natural Phase has a causal FIR candidate. The stopped common-stereo FIR path is composed by [SignalChain](../../../plugin/SignalChain/README.md). See its routing and latency restrictions for per-channel design and use on the host. Tap count is a developer API.

No optimality or hardware claim.

## 0.1.6 Natural Phase candidate

`MinimumPhaseFIR` designs a causal impulse from a one-sided magnitude target using real-cepstral folding, the existing FFT and a positive magnitude floor (see [mathematics](mathematics.md)). It truncates the causal tail to the requested developer tap count, so exact minimum-phase zeros and exact target magnitude are not guaranteed. Both FIR designers use a shared fixed-history direct convolver, avoiding a duplicate processing implementation. `latency()` for the causal candidate reports no fixed centered-impulse or lookahead delay; this is distinct from frequency-dependent group delay and phase distortion. The analog-frequency target is owned by [ParametricEQ](../../ParametricEQ/README.md). Phase selection, mutually exclusive modes and common-stereo limitations belong to [SignalChain](../../../plugin/SignalChain/README.md). Design and allocation are stopped-only. No target timing or maximum error over all filters has been established.

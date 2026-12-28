# PhaseProcessing — baseline implementation

Two headers: [PhaseProcessing](../include/PhaseProcessing/PhaseProcessing.h) designs FIR filters on the control thread, [Convolution](../include/PhaseProcessing/Convolution.h) runs them. [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md). The existing static IIR engine is the zero-latency path.

## Design

`windowedImpulse` turns a one-sided spectrum on a uniform grid into a FIR: inverse transform (the existing [FFT](../../FFT/README.md)), a delay, a Hann window that rises to 1 at the delay and falls to the last tap. `LinearPhaseFIR` is the mono filter on top of it, with an odd length up to 16383 taps: `configure` takes a magnitude, `configureAmplitude` a signed zero-phase amplitude (the cross paths of a stereo matrix need the sign), `configureSpectrum` a complex spectrum that is centred on taps/2. Every bin may reach 1e37, which keeps the float32 coefficients finite: a full bank of 30 dB bells reaches 1e36. [SignalChain](../../../plugin/SignalChain/README.md) designs both phase modes with the same function and owns the targets, the grids and the routing.

## Convolution

`FIRKernel` is one prepared filter: its coefficients, the 64 direct taps and the spectra of its partitions. It is immutable while a convolver reads it. `PartitionedConvolver` owns everything that depends on the signal: the input history, the input spectra and the output buffers, for up to two channels. A `FIRFilter` names the kernels and the basis: Left/Right, Mid/Side or the 2x2 matrix.

| Taps | Method | Block | Work |
|---|---|---:|---|
| 0 to 63 | direct | 1 | every sample |
| 64 to 1023 | overlap-save | 64 | at each 64-sample boundary |
| from 1024 | overlap-save | 512 | spread over the eight 64-sample boundaries of the next block |

An input block of 512 samples that ends at time t is transformed, multiplied and transformed back between t and t+448, and its output plays from t+512. That is why the large blocks start at tap 1024. The units of the job are the forward transforms, one multiplication per partition and output, and the inverse transforms; fixed weights distribute them over the slices. No thread, no allocation and no dependence on the size of the host block.

`exchange` replaces the filter while playing. Both filters read the one input history, and overlap-save keeps no output state, so the new one is valid without a refill. With a tail, the exchange starts at the next 512-sample boundary and computes the new tail during one block; without one it starts at the next 64-sample boundary. Then the outputs ramp linearly. While two filters run, multiplications and inverse transforms double and the forward transforms do not. `reset` completes a running exchange and clears the history.

Non-finite input and input above 1e15 count as silence. A non-finite output sample is replaced by zero.

## Limitations

Arithmetic is float32. The cost on the MPCs is not measured. No optimality or hardware claim.

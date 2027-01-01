# PhaseProcessing — baseline implementation

Three headers: [PhaseProcessing](../include/PhaseProcessing/PhaseProcessing.h) designs FIR filters on the control thread, [SplitTransform](../include/PhaseProcessing/SplitTransform.h) is its transform, [Convolution](../include/PhaseProcessing/Convolution.h) runs them. [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md). The existing static IIR engine is the zero-latency path.

## Design

`windowedImpulse` turns a one-sided spectrum on a uniform grid into a FIR: inverse transform, a delay, a Hann window that rises to 1 at the delay and falls to the last tap. `LinearPhaseFIR` is the mono filter on top of it, with an odd length up to 16383 taps: `configure` takes a magnitude, `configureAmplitude` a signed zero-phase amplitude (the cross paths of a stereo matrix need the sign), `configureSpectrum` a complex spectrum that is centred on taps/2. Every bin may reach 1e37, which keeps the float32 coefficients finite: a full bank of 30 dB bells reaches 1e36. [SignalChain](../../../plugin/SignalChain/README.md) designs both phase modes with the same function and owns the targets, the grids and the routing.

`SplitTransform` computes only what a FIR needs of a transform of up to 65536 points, in transforms of at most 4096 points of the existing [FFT](../../FFT/README.md): `inverse` the samples under the window, `forward` a list of bins. It is the split of the [pruned FFT](http://www.fftw.org/pruned.html) (consulted 2027-01-01), applied twice. It takes no fewer operations than the whole transform but far less memory. That matters because the control thread designs while audio runs on another core behind the same second-level cache, 1 MiB on Key 61: with the whole transform every callback during a design took up to 30 % longer.

## Convolution

`FIRKernel` is one prepared filter: its coefficients, the 64 direct taps and the spectra of its partitions. It is immutable while a convolver reads it. `PartitionedConvolver` owns everything that depends on the signal: the input history, the input spectra and the output buffers, for up to two channels. A `FIRFilter` names the kernels and the basis: Left/Right, Mid/Side or the 2x2 matrix.

| Taps | Method | Block | Work |
|---|---|---:|---|
| 0 to 63 | direct | 1 | every sample |
| 64 to 1023 | overlap-save | 64 | at each 64-sample boundary |
| from 1024 | overlap-save | 512 | spread over the eight 64-sample boundaries of the next block |

An input block of 512 samples that ends at time t is transformed, multiplied and transformed back between t and t+448, and its output plays from t+512. That is why the large blocks start at tap 1024. The units of the job are the forward transforms, one multiplication per partition and output, and the inverse transforms; fixed weights distribute them over the slices. No thread, no allocation and no dependence on the size of the host block.

`yieldEvery(samples)` tells the convolver that another stage does a large piece of work whenever that many samples have passed since the last reset of both. The tail then leaves the last slice before that moment and the first two after it empty and does its work in the others. [SignalChain](../../../plugin/SignalChain/README.md) gives it the hop of the spectral stage, whose frame would otherwise fall into the same callback. The output is the same to the last bit.

`exchange` replaces the filter while playing. Both filters read the one input history, and overlap-save keeps no output state, so the new one is valid without a refill. With a tail, the exchange starts at the next 512-sample boundary and computes the new tail during one block; without one it starts at the next 64-sample boundary. Then the outputs cross over along the [fade shape](../../ParameterSmoother/docs/mathematics.md). While two filters run, multiplications and inverse transforms double and the forward transforms do not. `reset` completes a running exchange and clears the history.

Non-finite input and input above 1e15 count as silence. A non-finite output sample is replaced by zero.

## Limitations

Arithmetic is float32. The cost on the MPCs is not measured. No optimality or hardware claim.

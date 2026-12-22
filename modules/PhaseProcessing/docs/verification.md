# PhaseProcessing — verification

## Targeted baseline checks

Unity target produces a delayed impulse within 1e-12; coefficients are exactly symmetric; representative low-pass target passes DC and attenuates Nyquist within 0.01 linear magnitude error; invalid even tap count rejected.

[Executable test](../tests/test.cpp) · [Executed host evidence](../../../docs/engineering/host-validation.md).

## Production acceptance

See [remaining tasks](../../../TODO.md), [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

The known minimum-phase polynomial 1 + 0.5 z^-1 is reconstructed by the causal cepstrum within 1e-10 sample error in the exercised impulse test, without fixed delay. Invalid magnitude input retains the prior filter. The integrated analog-magnitude test is owned by [EQEngine](../../../plugin/EQEngine/README.md). Dense sweeps and exact zero-location guarantees after truncation remain open.

The streaming test compares each sample with a direct time-domain convolution across three history wraps. It covers both 511/512 and 2047/2048 taps, non-finite and very large finite inputs, a discontinuous target with long tails and a reset partway through an input block.

The [native Release run](benchmarks.md) covered all four quality settings. For each of 255, 511, 1023 and 2047 taps, evaluate the coefficients directly by Horner summation at 258 frequencies spanning DC to Nyquist, independent of the 4096-point design grid. Linear target 1 + 0.5 cos(w) with exact centered delay passed 8e-5 complex absolute error and 1e-10 radian residual phase. The causal polynomial 1 + 0.5 z^-1 passed 1e-10 complex error. The [signal-chain test](../../../plugin/SignalChain/tests/test.cpp) checks independent channels with unequal impulse amplitudes and rejects unsupported Mid placement for the stereo-only linear path. No arbitrary routing matrix is implied.

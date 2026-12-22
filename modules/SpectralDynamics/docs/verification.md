# SpectralDynamics — verification

## Targeted baseline checks

Zero range reconstructs a deterministic multitone stream delayed by N with error below 1e-11; impulses at several FFT lengths reconstruct within 1e-12; reset clears output; a coherent tone is attenuated and per-bin reduction is reported; invalid ratio rejected.

[Executable test](../tests/test.cpp) · [Executed host evidence](../../../docs/engineering/host-validation.md).

## Production acceptance

See [remaining tasks](../../../TODO.md), [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

Density tests compare narrow and wide suppression on a coherent tone, verify signed bounds and zero correction outside the mask, reject invalid values, and verify exact zero-range reconstruction at several density settings.

Linked test verifies a constant stereo amplitude ratio under active suppression, equal gain arrays, and zero output after pair reset. See [current evidence](../../../docs/engineering/host-validation.md).

The adaptive timing test compares first-frame gain with manual timing for a strong onset. Integrated allocation and partition checks enable automatic timing in the composed chain.

Auto threshold tests cover steady reference, abrupt rise and silence after reset; auto range tests cover initial cap, sustained convergence and zero-range reconstruction. Integrated linked auto-mode processing is exercised in the allocation and block-partition test. [Current evidence](../../../docs/engineering/host-validation.md).

An offline direct DFT and inverse DFT compare the actual overlap-add output and every reported gain bin with an independent hard-knee calculation. The oracle checks 64- and 256-sample FFTs at 44.1 and 96 kHz, includes tone onset and trailing silence, and proves that gains change only on completed frames. Output and frame-gain absolute error stay below 1e-10. Target display delivery is outside this standalone check.

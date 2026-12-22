# Host baseline

[Public API](../include/RTAAnalyzer/RTAAnalyzer.h) aggregates calibrated one-sided FFT energy from [SpectrumAnalyzer](../../SpectrumAnalyzer/README.md); no second FFT or UI renderer. Constructor precomputes base-2 fractional octave bands around 1 kHz and fractional bin overlaps, clipped to requested range. Power-domain averaging occurs without allocating during update. Flat weighting only; not an IEC 61260 class-certified filter bank. Very narrow bands relative to FFT spacing inherit frequency-resolution error. See [mathematics](mathematics.md) and [tests](../tests/test.cpp).

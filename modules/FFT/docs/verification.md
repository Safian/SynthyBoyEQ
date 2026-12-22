# FFT verification

The [Release test](../tests/test.cpp) passed on the [measured host](benchmarks.md). All 16 supported powers of two from 2 to 65536 reconstruct a complex midpoint impulse exactly and produce the exact alternating spectrum. Ordinary C++ heap allocation count remains unchanged across its transforms. Independent direct DFT at DC, floor(N/3), Nyquist and N−1 agrees within 1e-10 N for complex tones. Round-trip error stays below 1e-12 absolute. Small transforms retain all-bin comparison. Invalid lengths at execution and null pointers are rejected.

The packed real test compares all bins against the complex transform through size 8192. It also edits the spectrum and independently compares both interleaved inverse outputs. DC and Nyquist are exercised and measured transforms allocate no heap storage.

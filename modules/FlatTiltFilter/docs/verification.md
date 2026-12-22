# Verification

[Executable test](../tests/test.cpp) checks pivot normalization, identity, finite impulse output and less than 0.3 dB error against the requested digital log-frequency slope at 101 points from 100 Hz to 4 kHz for 44.1/48/96/192 kHz and slopes −6/−3/0/+3/+6 dB/oct. This is a declared **interior test interval**, not a full-band tolerance.

## Full design-band characterization

Apple Clang 21.0.0, arm64 macOS, C++17 -O3. The four rates above, pivots at both design edges plus 100 and 1000 Hz, and all 25 slopes at 0.5 dB/oct spacing produced 400 configurations. Each compares 257 log-spaced frequency responses with the independent [digital target](mathematics.md). A centered least-squares line fits gain in dB versus log₂ frequency. Maximum slope discrepancy was 0.188 dB/oct (regression limit 0.19). Maximum pointwise deviation was 17.39 dB (regression limit 17.5). These limits characterize the existing approximation. The large edge error precludes claiming full-band accuracy. At the original 1 kHz pivot the interior test reached 0.223 dB maximum error. [Benchmarks](benchmarks.md) cover the four-section implementation.

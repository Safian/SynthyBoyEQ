# Verification

[Executable test](../tests/test.cpp) compares 201 log-spaced points from 20 Hz to 20 kHz with the straight line, at 44.1, 48, 96 and 192 kHz, pivots of 20, 100, 1000 and 20000 Hz and all 25 slopes from −6 to +6 dB/oct. The largest distance was 0.267 dB (limit 0.3 dB), at 44.1 kHz and 6 dB/oct. The impulse output stays finite. [Benchmarks](benchmarks.md) were taken with four sections; the design has five now.

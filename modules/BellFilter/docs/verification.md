# BellFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/BellFilter-build && cmake --build /tmp/BellFilter-build && ctest --test-dir /tmp/BellFilter-build --output-on-failure`.

## Independent section checks

Host, C++17. Rates of 44.1, 48, 96 and 192 kHz. The reference is the analog prototype in real frequency, between 20 Hz and 20 kHz at 44.1 kHz and the same share of the higher rates. Frequencies from 10 Hz to 0.499 of the sample rate, Q 0.1 to 20 and gains of ±30 dB: the gain at the centre and 0 dB at 0 Hz within 1e-6 dB, no higher level beside the centre, and a boost and its cut in series flat within 1e-6 dB. Below 0.4 of the rate the largest distance from the analog bell was 1.31 dB, at ±30 dB (limit 1.5 dB). A 500 Hz filter at 48 kHz with Q 0.3, 1 and 8 must follow it within 0.02 dB up to 2 kHz, so a wrong Q or gain shows. The [accuracy report](../../../tools/eq-accuracy.sh) prints the values and has its own copy of the prototypes.

See [section cost and realization comparison](benchmarks.md). These checks cover section math, an explicit modulation experiment and host execution. Target timing, production automation and full signal-chain behavior require separate integration evidence.

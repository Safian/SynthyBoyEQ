# HighCutFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/HighCutFilter-build && cmake --build /tmp/HighCutFilter-build && ctest --test-dir /tmp/HighCutFilter-build --output-on-failure`.

## Independent section checks

Host, C++17. Rates of 44.1, 48, 96 and 192 kHz. The reference is the analog prototype in real frequency, between 20 Hz and 20 kHz at 44.1 kHz and the same share of the higher rates. Frequencies from 10 Hz to 0.499 of the sample rate and Q 0.1 to 20: 0 dB at 0 Hz and the level Q at the corner within 1e-5 dB; −3.0103 dB for one pole. Above −40 dB the largest distance from the analog curve is limited to 1.8 dB, for one pole 1.6 dB. A 500 Hz filter at 48 kHz with Q 0.3, 1 and 8 must follow it within 0.02 dB up to 2 kHz, so a wrong Q or gain shows. The [accuracy report](../../../tools/eq-accuracy.sh) prints the values and has its own copy of the prototypes.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

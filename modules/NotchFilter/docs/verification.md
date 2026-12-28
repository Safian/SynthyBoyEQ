# NotchFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/NotchFilter-build && cmake --build /tmp/NotchFilter-build && ctest --test-dir /tmp/NotchFilter-build --output-on-failure`.

## Independent section checks

Host, C++17. Rates of 44.1, 48, 96 and 192 kHz. The reference is the analog prototype in real frequency, between 20 Hz and 20 kHz at 44.1 kHz and the same share of the higher rates. Frequencies from 10 Hz to 0.499 of the sample rate and Q 0.1 to 20: a residue at the centre below 1e-7 and 0 dB at 0 Hz. Above −20 dB the distance from the analog notch is limited to 1 dB for centres below 0.4 of the rate, and to 1.2 dB from 0.48 to 0.499. There a move by 0.01 % changes no level by more than 0.1 dB. A periodic full-scale 1500 Hz sine at 48 kHz and Q 20 leaves less than 1e-12 RMS, and the silence after it less than 1e-30. A 500 Hz filter at 48 kHz with Q 0.3, 1 and 8 must follow it within 0.02 dB up to 2 kHz, so a wrong Q or gain shows. The [accuracy report](../../../tools/eq-accuracy.sh) prints the values and has its own copy of the prototypes.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

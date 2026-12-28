# HighShelfFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/HighShelfFilter-build && cmake --build /tmp/HighShelfFilter-build && ctest --test-dir /tmp/HighShelfFilter-build --output-on-failure`.

## Independent section checks

Host, C++17. Rates of 44.1, 48, 96 and 192 kHz. The reference is the analog prototype in real frequency, between 20 Hz and 20 kHz at 44.1 kHz and the same share of the higher rates. Frequencies from 10 Hz to 0.499 of the sample rate, Q 0.1 to 20 and gains of ±30 dB: 0 dB at 0 Hz and boost against cut within 1e-6 dB. The largest distance from the analog shelf is limited to 0.6 dB up to Q 1 and 6 dB above. Moving the frequency by 0.01 % in 2000 places changes no level by more than 0.1 dB. A 500 Hz filter at 48 kHz with Q 0.3, 1 and 8 must follow it within 0.02 dB up to 2 kHz, so a wrong Q or gain shows. The [accuracy report](../../../tools/eq-accuracy.sh) prints the values and has its own copy of the prototypes.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

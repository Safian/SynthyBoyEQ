# HighShelfFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/HighShelfFilter-build && cmake --build /tmp/HighShelfFilter-build && ctest --test-dir /tmp/HighShelfFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. Gain spans −30, −6, 0, 6 and 30 dB. Q spans 0.1, 0.707, 2 and 20. At 1 kHz and 0.45, 0.49 and 0.499 times the sample rate, DC and Nyquist endpoint errors were below 1e-8 relative. At warped ratios 1/16 through 16 in 1/32-octave steps, the analog prototype agreed within 6.04e-10 relative (limit 1e-7). Peak overshoot above the higher endpoint reached 25.71 dB at resonant settings, remaining below 1e-6 dB for Q 0.1 and 0.707.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

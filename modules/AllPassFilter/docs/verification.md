# AllPassFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/AllPassFilter-build && cmake --build /tmp/AllPassFilter-build && ctest --test-dir /tmp/AllPassFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. Centers span 10, 100, 1000 Hz and 0.49 times the rate at Q 0.1, 0.707, 2 and 20. Six probe angles per design include DC, center and Nyquist. Magnitude departed from unity by less than 1e-7. The center delay from a symmetric phase difference agreed with 4Q/sin(ω₀) within 2.17e-5 relative (limit 3e-4). The minimum distance of a pole from the unit circle was 8.18e-6 (required above 7e-6).

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

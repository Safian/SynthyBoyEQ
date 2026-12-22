# BandPassFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/BandPassFilter-build && cmake --build /tmp/BandPassFilter-build && ctest --test-dir /tmp/BandPassFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. Centers span 10, 100, 1000 Hz and 0.49 times the rate at Q 0.1, 0.707, 2 and 20. At warped frequency ratios x of 0.01, 0.1, 0.5, 1, 2, 10 and 100 the analog magnitude 1/hypot(1, Q(x − 1/x)) predicted the response within 3.81e-10 absolute (limit 1e-7). Both endpoint gains stayed below 1e-12.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

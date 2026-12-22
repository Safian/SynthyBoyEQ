# NotchFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/NotchFilter-build && cmake --build /tmp/NotchFilter-build && ctest --test-dir /tmp/NotchFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. Centers span 10, 100, 1000 Hz and 0.49 times the rate at Q 0.1, 0.707, 2 and 20. The center magnitude was at most 2.19e-9 (limit 1e-7). Both positive roots of |x − 1/x| = 1/Q gave power 0.5 within 1e-7. A periodic full-scale 1500 Hz sine at 48 kHz and Q 20 left 1.72e-14 RMS over the final 16384 of 32768 samples (limit 1e-12). The peak over the same window of subsequent silence was below 1.86e-35 (limit 1e-30). These are double-precision numerical residuals.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

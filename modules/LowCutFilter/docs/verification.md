# LowCutFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/LowCutFilter-build && cmake --build /tmp/LowCutFilter-build && ctest --test-dir /tmp/LowCutFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. For 10, 15, 20, 40, 80 and 160 Hz, Butterworth cascades of orders 1–16 followed 1/hypot(1, x⁻ᴺ) at x = 0.1, 0.5, 1, 2 and 10 within 1.32e-7 relative (limit 1e-5). First-order poles remained inside the unit circle and the minimum second-order pole margin was 3.21e-5 (required above 3e-5).

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

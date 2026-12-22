# HighCutFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/HighCutFilter-build && cmake --build /tmp/HighCutFilter-build && ctest --test-dir /tmp/HighCutFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. At 0.4, 0.45, 0.49 and 0.499 times the sample rate, Butterworth cascades of orders 1–16 followed 1/hypot(1, xᴺ) at x = 0.5, 1, 2 and 4 within 1.11e-10 relative (limit 1e-7). At cutoff, the phase difference agreed within 6.96e-8 relative (limit 2e-6) with the sum of Re(1/(j − p))/sin(ω₀) over normalized analog poles p.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

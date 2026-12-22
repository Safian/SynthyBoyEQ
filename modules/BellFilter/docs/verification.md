# BellFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/BellFilter-build && cmake --build /tmp/BellFilter-build && ctest --test-dir /tmp/BellFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. Centers span 10, 1000 Hz and 0.49 times the rate. Q spans 0.1, 0.707, 2 and 20. Gain sweeps of −30, 0 and +30 dB checked center relative error and absolute DC and Nyquist error below 1e-6. A topology-preserving state variable bell with damping 1/(Q A), A = 10^(gain/40), mixes its band output at (A²−1)/(Q A). The static sine output matched production within 8.86e-13 (limit 1e-8). Over the next 1024 samples, reducing frequency toward half while reversing gain produced up to 0.304 sample amplitude difference between continuous-state transposed II and TPT. The comparison retains transposed states explicitly since configure resets them. This demonstrates that modulation is topology dependent.

See [section cost and realization comparison](benchmarks.md). These checks cover section math, an explicit modulation experiment and host execution. Target timing, production automation and full signal-chain behavior require separate integration evidence.

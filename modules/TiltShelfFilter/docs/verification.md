# TiltShelfFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/TiltShelfFilter-build && cmake --build /tmp/TiltShelfFilter-build && ctest --test-dir /tmp/TiltShelfFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. Gain spans −30, −6, 0, 6 and 30 dB. Q spans 0.1, 0.707, 2 and 20. At 10, 100, 1000 Hz and 0.49 times the sample rate, both designs met ±gain/2 dB endpoints within 1e-7 relative and unity midpoint within 1e-6. The dedicated reciprocal analog alternative uses (A s² + √A s/Q + 1)/(s² + √A s/Q + A) at s = jx, A = 10^(gain/40). Magnitude products at reciprocal x pairs (0.1, 0.25, 0.5, 0.75, 1) differed from unity by at most 6.14e-8 for the cascade and below 1e-12 for the alternative. Shapes differed by up to 21.73 dB, so substitution would change the sound.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

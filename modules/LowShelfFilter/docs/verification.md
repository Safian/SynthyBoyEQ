# LowShelfFilter — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/LowShelfFilter-build && cmake --build /tmp/LowShelfFilter-build && ctest --test-dir /tmp/LowShelfFilter-build --output-on-failure`.

## Independent section checks

Apple Clang 21, C++17, -O3 on arm64 macOS. Rates of 44.1, 48, 96 and 192 kHz include stress points outside the UI range. The analog reference uses x = tan(ω/2)/tan(ω₀/2), where ω₀ is the digital center or corner angle. Gain spans −30, −6, 0, 6 and 30 dB. Q spans 0.1, 0.707, 2 and 20. At 10, 100, 1000 Hz and 0.4 times the sample rate, endpoint relative errors were below 1e-7. The analog reference agreed within 2.29e-7 relative at warped ratios 1/16 through 16 in 1/32-octave steps (limit 1e-6). Mapping each analog pole and zero by exp(s/Fs) with gain normalized at DC preserved DC but missed unity at Nyquist by up to 50.49 dB. Peak overshoot above the higher endpoint measured 25.71 dB for RBJ versus 43.87 dB for matched z. Keep the bilinear design.

See [section cost and realization comparison](benchmarks.md). These checks cover static section math and host execution only. Target timing, modulation and full signal-chain behavior require separate integration evidence.

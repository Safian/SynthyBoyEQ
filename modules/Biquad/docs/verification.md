# Biquad — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/Biquad-build && cmake --build /tmp/Biquad-build && ctest --test-dir /tmp/Biquad-build --output-on-failure`.

## Independent checks

On Apple Clang 21.0.0, arm64 macOS, C++17 -O3, the public kernel was checked against direct form I on a 10000-sample two-tone signal (absolute tolerance 1e-12). For constant-peak band-pass sections at 10 Hz, 1 kHz and 23.52 kHz, 48 kHz sample rate and Q 0.1, 0.707, 2 and 20, direct form II and a trapezoidal state variable reference agreed with production within 4.57e-13 absolute (limit 1e-9) over 8192 samples including impulse, tone and silence. The topology-preserving reference uses g = tan(πf/Fs), damping 1/Q and band output scaled by damping.

Minimum pole margin from quadratic roots exceeded 3.27e-5 (limit 3e-5). Both real unit-circle boundaries are rejected. A unit delay discarded the smallest subnormal and preserved 1e-299. See [production cost](benchmarks.md) for a separate time-domain realization comparison. These tests cover fixed coefficients only.

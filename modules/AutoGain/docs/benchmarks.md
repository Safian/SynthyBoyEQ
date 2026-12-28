# AutoGain native benchmark

The [production header](../include/AutoGain/AutoGain.h) at `a8ae74e` ran on Apple M5 Pro, macOS 27.3 arm64, Apple Clang 21.0.0 with `-std=c++17 -O3 -DNDEBUG`. Use the include flags from the standalone test build.

The capture of that commit kept block lists; the current fixed histograms have not been timed, so the size below is historic. Use the stereo capture process(x,−x,x/2,−x/2) with default capacity for both meters. The capture returned +6.0206 dB. This measures the continuous capture path, excluding stopped response estimation and gate scans.

Replay a 48 kHz block of 128 samples with `x[i]=(i-64.)/64.` for zero-based i. Use 64 warmup blocks then 101 measured blocks, no parameter updates. Time each block with `std::chrono::steady_clock`, including accumulation of return values and one volatile checksum store. Convert each duration to integer nanoseconds. Retain timer overhead. Quantiles use nearest ranks 51 and 100.

| Median ns/block | p99 | Maximum | State and capture bytes | Audio delay samples |
|---:|---:|---:|---:|---:|
| 2042 | 2083 | 2333 | 96672 | 0 |

Exact durations in ns × observations were 2000 × 11, 2041 × 15, 2042 × 69, 2083 × 5, 2333 × 1.

CPU frequency and cycle counters were unavailable. This measures a native processing loop, with no MPC firmware, host callbacks or GPU. The maximum is observational. Whole-device limits belong to PERF-01.

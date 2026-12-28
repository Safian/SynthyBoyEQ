# EnvelopeFollower native benchmark

The RMS path has changed since the measured revision (window mean square before attack and release); not measured again.

The [production header](../include/EnvelopeFollower/EnvelopeFollower.h) at `a8ae74e` ran on Apple M5 Pro, macOS 27.3 arm64, Apple Clang 21.0.0 with `-std=c++17 -O3 -DNDEBUG`. Use the standalone CMake-generated contracts where required.

Run `process(x)` on an initially reset RMS detector with 10 ms attack, 100 ms release and adaptive timing enabled. Keep the state across blocks.

Replay a 48 kHz mono block of 128 doubles with `x[i]=(i-64.)/64.` for zero-based i. Use 64 warmup blocks then 101 measured blocks, no parameter updates. Time each block with `std::chrono::steady_clock`, including accumulation into a double and one volatile checksum store. Convert each duration to integer nanoseconds. Retain timer overhead. Quantiles use nearest ranks 51 and 100.

| Median ns/block | p99 | Maximum | State bytes | Delay samples |
|---:|---:|---:|---:|---:|
| 1000 | 1042 | 1042 | 48 | 0 |

Exact durations in ns × observations were 958 × 12, 959 × 9, 1000 × 78, 1042 × 2.

The clock is coarse relative to small blocks. CPU frequency and cycle counters were unavailable. This measures a native processing loop, with no MPC firmware, host callbacks or GPU. The maximum is observational. Whole-device limits belong to PERF-01.

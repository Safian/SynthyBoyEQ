# SidechainDetector native benchmark

The [production header](../include/SidechainDetector/SidechainDetector.h) at `a8ae74e` ran on Apple M5 Pro, macOS 27.3 arm64, Apple Clang 21.0.0 with `-std=c++17 -O3 -DNDEBUG`. Use the include flags from the standalone test build.

Use one mono detector with 400 Hz HPF, 4 kHz LPF, peak mode, 10 ms attack, 100 ms release and adaptive timing. No linked filter. Sum process(x).

Replay a 48 kHz block of 128 doubles with `x[i]=(i-64.)/64.` for zero-based i. Use 64 warmup blocks then 101 measured blocks, no parameter updates. Time each block with `std::chrono::steady_clock`, including accumulation into a double and one volatile checksum store. Convert each duration to integer nanoseconds. Retain timer overhead. Quantiles use nearest ranks 51 and 100.

| Median ns/block | p99 | Maximum | State bytes | Audio delay samples |
|---:|---:|---:|---:|---:|
| 958 | 1208 | 1208 | 224 | 0 |

Exact durations in ns × observations were 916 × 1, 917 × 2, 958 × 51, 959 × 24, 1000 × 9, 1041 × 2, 1042 × 7, 1083 × 1, 1084 × 1, 1125 × 1, 1208 × 2.

CPU frequency and cycle counters were unavailable. This measures a native processing loop, with no MPC firmware, host callbacks or GPU. The maximum is observational. Whole-device limits belong to [PERF-01](../../../TODO.md#integration).

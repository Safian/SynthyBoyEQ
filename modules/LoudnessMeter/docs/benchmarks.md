# LoudnessMeter native benchmark

The [production header](../include/LoudnessMeter/LoudnessMeter.h) at `a8ae74e` ran on Apple M5 Pro, macOS 27.3 arm64, Apple Clang 21.0.0 with `-std=c++17 -O3 -DNDEBUG`. Use the include flags from the standalone test build.

The meter of that commit kept a list of 6000 blocks; the current fixed histogram has not been timed, so the size below is historic. Use stereo process(x,−x) with the default 6000-block capacity. The final integrated reading was −1.577161 LUFS. The stopped scan is excluded.

Replay a 48 kHz block of 128 samples with `x[i]=(i-64.)/64.` for zero-based i. Use 64 warmup blocks then 101 measured blocks, no parameter updates. Time each block with `std::chrono::steady_clock`, including accumulation of return values and one volatile checksum store. Convert each duration to integer nanoseconds. Retain timer overhead. Quantiles use nearest ranks 51 and 100.

| Median ns/block | p99 | Maximum | State and capture bytes | Audio delay samples |
|---:|---:|---:|---:|---:|
| 1500 | 1542 | 1542 | 48336 | 0 |

Exact durations in ns × observations were 1458 × 1, 1500 × 73, 1541 × 11, 1542 × 16.

CPU frequency and cycle counters were unavailable. This measures a native processing loop, with no MPC firmware, host callbacks or GPU. The maximum is observational. Whole-device limits belong to PERF-01.

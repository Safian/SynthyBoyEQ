# DynamicsGainComputer native benchmark

The [production header](../include/DynamicsGainComputer/DynamicsGainComputer.h) at `a8ae74e` ran on Apple M5 Pro, macOS 27.3 arm64, Apple Clang 21.0.0 with `-std=c++17 -O3 -DNDEBUG`. Use the standalone CMake-generated contracts where required.

Compression. Use `signedDynamicGainDb(48*x-24,-24,2,6,-12,DynamicsMode::CompressAbove)` and accumulate the returned value. The range cap belongs to the calling EQ band. The gain computer is stateless.

Replay a 48 kHz mono block of 128 doubles with `x[i]=(i-64.)/64.` for zero-based i. Use 64 warmup blocks then 101 measured blocks, no parameter updates. Time each block with `std::chrono::steady_clock`, including accumulation into a double and one volatile checksum store. Convert each duration to integer nanoseconds. Retain timer overhead. Quantiles use nearest ranks 51 and 100.

| Median ns/block | p99 | Maximum | State bytes | Delay samples |
|---:|---:|---:|---:|---:|
| 84 | 125 | 125 | 0 | 0 |

Exact durations in ns × observations were 83 × 45, 84 × 23, 125 × 33.

The clock is coarse relative to small blocks. CPU frequency and cycle counters were unavailable. This measures a native processing loop, with no MPC firmware, host callbacks or GPU. The maximum is observational. Whole-device limits belong to [PERF-01](../../../TODO.md#integration).

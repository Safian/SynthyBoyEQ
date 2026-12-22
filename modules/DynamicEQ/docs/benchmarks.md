# DynamicEQ native benchmark

The [production header](../include/DynamicEQ/DynamicEQ.h) at `a8ae74e` ran on Apple M5 Pro, macOS 27.3 arm64, Apple Clang 21.0.0 with `-std=c++17 -O3 -DNDEBUG`. Use the include flags from the standalone test build.

Use one stereo Bell at 1 kHz, Q 1, −9 dB range, linked detection, both automatic options on, detector cuts at 400 and 4000 Hz and other defaults unchanged. Feed x and −x into both input pairs and accumulate left minus right. This measures a settled path, excluding transition and telemetry queries.

Replay a 48 kHz block of 128 doubles with `x[i]=(i-64.)/64.` for zero-based i. Use 64 warmup blocks then 101 measured blocks, no parameter updates. Time each block with `std::chrono::steady_clock`, including accumulation into a double and one volatile checksum store. Convert each duration to integer nanoseconds. Retain timer overhead. Quantiles use nearest ranks 51 and 100.

| Median ns/block | p99 | Maximum | State bytes | Audio delay samples |
|---:|---:|---:|---:|---:|
| 2333 | 2917 | 2917 | 800 | 0 |

Exact durations in ns × observations were 2083 × 1, 2084 × 2, 2125 × 2, 2166 × 2, 2167 × 2, 2208 × 3, 2209 × 2, 2250 × 29, 2291 × 1, 2292 × 5, 2333 × 6, 2334 × 2, 2375 × 3, 2458 × 2, 2542 × 1, 2583 × 1, 2584 × 1, 2625 × 1, 2666 × 1, 2667 × 3, 2709 × 1, 2750 × 6, 2791 × 3, 2792 × 3, 2833 × 5, 2834 × 3, 2875 × 7, 2916 × 1, 2917 × 2.

CPU frequency and cycle counters were unavailable. This measures a native processing loop, with no MPC firmware, host callbacks or GPU. The maximum is observational. Whole-device limits belong to [PERF-01](../../../TODO.md#integration).

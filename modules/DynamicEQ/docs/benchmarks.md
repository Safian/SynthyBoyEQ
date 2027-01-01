# DynamicEQ native benchmark

## Table-driven stage

Apple M5 Pro, Apple Clang, `-O3 -DNDEBUG`, 44.1 kHz. 24 enabled stereo bands (Bell and shelves, Range −12 dB, ratio 4, Peak, band linked), one 128-sample block of noise, median of 3000 blocks:

| Signal against threshold | Static gain 6 dB | Static gain 0 dB | Former parallel correction |
|---|---:|---:|---:|
| below the knee | 55 µs | 43 µs | 34 µs |
| reduction clamped at the Range | 55 µs | 45 µs | 35 µs |
| inside a 48 dB knee | 71 µs | 58 µs | 36 µs |

One `configure` takes about 3 µs for a Bell and 66 µs for a shelf; the former one took under 0.1 µs. `sizeof(DynamicEQ)` was 3160 bytes (880 before). No MPC measurement.

`sizeof(DynamicEQ)` is 11072 bytes. The following times are from the build with the first cascades (9120 bytes). One stereo Bell with Static Gain 6 dB on the same Mac (`-O2`, 10 s of audio) took 27 ns per sample at 12 dB/oct, 31 ns at 24, 37 ns at 48 and 55 ns at 96 dB/oct, detector included. The load on Key 61 is in the [callback measurements](../../../plugin/EQEngine/benchmarks/mpc-host.md#key-61-steep-slopes-and-stereo-link-round-of-2026-12-31).

## Block kernel on Key 61

ARMv7 (GCC 12.2, `-O3`), Key 61 at 1.6 GHz, best of 9 runs, 24 stereo Bells in one piece with their static band, gain moving at every control tick, µs per 128 frames:

| Slope | Stereo Link | Filter, gain at rest | Filter, gain moving |
|---|---|---:|---:|
| 12 dB/oct | 100 % | 87 | 151 |
| 12 dB/oct | 0 % | 90 | 211 |
| 24 dB/oct | 100 % | 151 | 234 |
| 24 dB/oct | 0 % | 154 | 307 |
| 48 dB/oct | 100 % | 232 | 354 |
| 48 dB/oct | 0 % | 237 | 451 |
| 96 dB/oct | 100 % | 445 | 650 |
| 96 dB/oct | 0 % | 451 | 803 |

The whole stage at 96 dB/oct, detector included, against the build before it (`2f5b584`):

| Threshold | Stereo Link | Before | Now |
|---|---|---:|---:|
| -120 dB, the gain rests at the Range | 100 % | 1550 | 695 |
| -120 dB | 0 % | 1924 | 782 |
| -20 dB, the gain moves all the time | 100 % | 1930 | 875 |
| -20 dB | 0 % | 2667 | 1077 |

The table of the build before it was measured with a gain at rest in the whole stage, not with a moving one as it said. A section costs 18 ns per stereo sample (28 ns before). What did not help: two channels side by side with four sections at once (more registers needed than there are), widening the coefficients with vector instructions, and `-mtune=cortex-a17`. GCC takes a comparison of singles (`vcgtq_f32`) apart into four scalar ones on ARMv7, so `Quad::above` compares the bits as integers. Single precision would be faster still, but its rounding noise rises towards low corners, so the filter stays in double precision.

## Former parallel correction

The [production header](../include/DynamicEQ/DynamicEQ.h) at `a8ae74e` ran on Apple M5 Pro, macOS 27.3 arm64, Apple Clang 21.0.0 with `-std=c++17 -O3 -DNDEBUG`. Use the include flags from the standalone test build.

Use one stereo Bell at 1 kHz, Q 1, −9 dB range, linked detection, both automatic options on, detector cuts at 400 and 4000 Hz and other defaults unchanged. Feed x and −x into both input pairs and accumulate left minus right. This measures a settled path, excluding transition and telemetry queries.

Replay a 48 kHz block of 128 doubles with `x[i]=(i-64.)/64.` for zero-based i. Use 64 warmup blocks then 101 measured blocks, no parameter updates. Time each block with `std::chrono::steady_clock`, including accumulation into a double and one volatile checksum store. Convert each duration to integer nanoseconds. Retain timer overhead. Quantiles use nearest ranks 51 and 100.

| Median ns/block | p99 | Maximum | State bytes | Audio delay samples |
|---:|---:|---:|---:|---:|
| 2333 | 2917 | 2917 | 800 | 0 |

Exact durations in ns × observations were 2083 × 1, 2084 × 2, 2125 × 2, 2166 × 2, 2167 × 2, 2208 × 3, 2209 × 2, 2250 × 29, 2291 × 1, 2292 × 5, 2333 × 6, 2334 × 2, 2375 × 3, 2458 × 2, 2542 × 1, 2583 × 1, 2584 × 1, 2625 × 1, 2666 × 1, 2667 × 3, 2709 × 1, 2750 × 6, 2791 × 3, 2792 × 3, 2833 × 5, 2834 × 3, 2875 × 7, 2916 × 1, 2917 × 2.

CPU frequency and cycle counters were unavailable. This measures a native processing loop, with no MPC firmware, host callbacks or GPU. The maximum is observational. Whole-device limits belong to PERF-01.

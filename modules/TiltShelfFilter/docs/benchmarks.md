# TiltShelfFilter section cost

Measured before the matched design. The filter was two sections then and is one now. On 2026-12-20 the [runner](../../../tools/bench-filter-sections.cpp) used the public headers from `a8ae74e` with Apple Clang 21.0.0 on Apple M5 Pro, macOS 27.3. Static 1000 Hz, Q 0.707, +12 dB. One mono 48 kHz filter, 128 samples per block, repeated three-cycle sine at amplitude 0.5, 128 warmup blocks then 1000 timed blocks. Each timed loop includes a checksum. The two paths add no buffering latency.

| Path | Median ns/block | p99 | Maximum | State with coefficients |
|---|---:|---:|---:|---:|
| Production transposed II | 542 | 583 | 667 | 112 B |
| Direct I comparison | 916 | 917 | 1000 | 144 B |

[Raw timings](../benchmarks/results/arm64-macos.csv) use one row per method, with module, method and nanoseconds in acquisition order. Peak absolute difference on 32768 seeded noise samples followed by 32768 zeros was 7.21645e-15 (limit 1e-9). Direct I needs two extra doubles per section and uses different intermediate guards. Retain the shared kernel until target cost is known. Host measurements exclude preparation and UI. CPU cycles were unavailable. Maxima do not bound MPC execution.

Run from the repository root in Bash or Zsh.

```sh
clang++ -O3 -std=c++17 -Wall -Wextra -DGAIN_SECTIONS -Imodules/{HighShelfFilter,LowShelfFilter,BellFilter,TiltShelfFilter,Biquad}/include tools/bench-filter-sections.cpp -o /tmp/eq-sections
/tmp/eq-sections
```

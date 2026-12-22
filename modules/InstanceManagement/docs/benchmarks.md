# InstanceManagement control-thread benchmark

Measured an uncontended publish and snapshot for one open instance with 1,025 bins at 48 kHz on 2026-12-20, Darwin 27.3.0 arm64 T6050, Apple clang 21, CMake Release (-O3 -DNDEBUG), base a8ae74e plus this qualification patch. Run the standalone target from this module.

```sh
cmake -S . -B /tmp/InstanceManagement-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/InstanceManagement-build --target test_InstanceManagement
/tmp/InstanceManagement-build/test_InstanceManagement --measure
```

[Raw nanoseconds](../benchmarks/results/control-host.csv) for 256 batches of 64 operations following 32 warmup batches, using steady_clock. Divide each batch by 64. Median, nearest-rank p99 and highest observed batch average were 565.44, 728.52 and 924.48 ns/operation. The registry occupies 2,632 bytes excluding heap payloads. Each populated 1,025-bin vector adds 8,200 bytes before allocator overhead, including a separate copy on snapshot. No audio channel processing or algorithmic audio latency. No cycles or MPC measurements. These results do not bound scheduling delays or worst-case execution time.

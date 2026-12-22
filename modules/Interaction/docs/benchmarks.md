# Interaction control-thread benchmark

Measured one forward navigation over a sparse 19-band bank with frequency ties on 2026-12-20, Darwin 27.3.0 arm64 T6050, Apple clang 21, CMake Release (-O3 -DNDEBUG), base a8ae74e plus this qualification patch. Run the standalone target from this module.

```sh
cmake -S . -B /tmp/Interaction-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/Interaction-build --target test_Interaction
/tmp/Interaction-build/test_Interaction --measure
```

[Raw nanoseconds](../benchmarks/results/control-host.csv) for 256 batches of 64 operations following 32 warmup batches, using steady_clock. Divide each batch by 64. Median, nearest-rank p99 and highest observed batch average were 113.92, 136.06 and 141.28 ns/operation. BandSelection occupies 224 bytes and allocates no heap storage. No audio channel processing or algorithmic audio latency. No cycles or MPC measurements. These results do not bound scheduling delays or worst-case execution time.

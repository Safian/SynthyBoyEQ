# ParameterSmoother benchmark

Apple M5 Pro, arm64 macOS, Apple Clang 21.0.0, CMake Release. Each sample in the [raw run](../benchmarks/results/arm64-macos.csv) is the time of 2,048 iterations divided by 2,048. Each iteration sets eight targets and reads sixteen ramp samples per target, with an observable output sum.

| Samples | Median ns/iteration | p99 ns/iteration | Maximum ns/iteration |
|---:|---:|---:|---:|
| 101 | 26.45 | 27.79 | 28.50 |

Run from the module directory.

```sh
cmake -S . -B /tmp/ParameterSmoother-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/ParameterSmoother-build --target test_ParameterSmoother
/tmp/ParameterSmoother-build/test_ParameterSmoother --measure
```

The measured workload is the scalar ramp and update loop. The timing does not cover MPC scheduling or the complete EQ callback.

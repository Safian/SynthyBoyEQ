# StereoBalance verification

Two traversals of 8,193 dyadic points check exact endpoint interpolation, gain monotonicity and total squared gain. The sum of absolute channel changes is exactly 1/4096 each step, including the center crossing. Nonfinite and just-outside inputs are rejected. This tests the gain law on prescribed ramps. The caller owns smoothing time.

[Standalone test](../tests/test.cpp) passed on the [measured host](../../StereoProcessing/docs/benchmarks.md). Run from this module directory.

```sh
cmake -S . -B /tmp/StereoBalance-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/StereoBalance-build --target test_StereoBalance
/tmp/StereoBalance-build/test_StereoBalance
```

These kernel checks do not certify MPC behavior.

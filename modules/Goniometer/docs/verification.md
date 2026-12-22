# Goniometer verification

Test silence, mono, opposite channels and independent ramps with 127 input pairs and every capacity from 0 to 128. Exact inverse reconstruction uses dyadic inputs up to ±3.9375 and an integer sampling oracle. Guard points check bounds. Nonfinite pairs map to zero. There are no tunable parameters. GPU orientation and display clipping require separate validation.

[Standalone test](../tests/test.cpp) passed on the [measured host](../../StereoProcessing/docs/benchmarks.md). Run from this module directory.

```sh
cmake -S . -B /tmp/Goniometer-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/Goniometer-build --target test_Goniometer
/tmp/Goniometer-build/test_Goniometer
```

These kernel checks do not certify MPC behavior.

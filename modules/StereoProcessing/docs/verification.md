# StereoProcessing verification

All five placements use an independent L/R projection and first-order difference equation on 1,024 samples twice with reset. Maximum allowed absolute errors are 1e-14 for reconstruction and 1e-13 for full routing, selected-only output and Side mono compatibility. The [adapter test](../../../platform/MPC/SDKAdapter/tests/test_host_advanced.cpp) covers linked edits and L/R/M/S monitors separately from the Biquad dependency.

[Standalone test](../tests/test.cpp) passed on the [measured host](benchmarks.md). Run from this module directory.

```sh
cmake -S . -B /tmp/StereoProcessing-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/StereoProcessing-build --target test_StereoProcessing
/tmp/StereoProcessing-build/test_StereoProcessing
```

These kernel checks do not certify MPC behavior.

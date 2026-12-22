# StereoWidth verification

Sweep 201 integer widths × nine endpoint/center gain pairs × 64 samples × four input relationships (mono, Side, independent tones and left only). Compare the direct crossfeed matrix and mono sum to 1e-12 absolute. Check unity reconstruction to 1e-15 and unscaled mono sum to 1e-14. The public StereoProcessing dependency supplies the transform.

[Standalone test](../tests/test.cpp) passed on the [measured host](../../StereoProcessing/docs/benchmarks.md). Run from this module directory.

```sh
cmake -S . -B /tmp/StereoWidth-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/StereoWidth-build --target test_StereoWidth
/tmp/StereoWidth-build/test_StereoWidth
```

These kernel checks do not certify MPC behavior.

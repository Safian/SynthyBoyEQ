# DynamicsGainComputer — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/DynamicsGainComputer-build && cmake --build /tmp/DynamicsGainComputer-build && ctest --test-dir /tmp/DynamicsGainComputer-build --output-on-failure`. See [integration evidence](../../../docs/engineering/host-validation.md).

## Qualification on macOS

The reference integrates hard-knee transfer lines over uniformly shifted thresholds. The active interval is linear, so its midpoint gives the exact mean. Both modes were checked at 257 offsets, three thresholds, five ratios, four knees and five signed ranges (154,200 cases). Absolute error must stay below 1e-11 dB. At both knee endpoints a 1e-8 dB perturbation must change gain by less than 1.01e-6 dB, allowing the maximum expansion slope of 99. These bounds cover finite inputs in the tested region, not coefficient smoothing by a caller.

The standalone Release executable passed against the [public contract](../parameters.json). The module declares no external DSP dependencies. [Native cost and limitations](benchmarks.md).

# Dither — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/Dither-build && cmake --build /tmp/Dither-build && ctest --test-dir /tmp/Dither-build --output-on-failure`. See [integration evidence](../../../docs/engineering/host-validation.md).

## Qualification on macOS

At 16 and 24 bits, measure 262,144 samples per input at zero, +0.25 LSB, −0.5 LSB and 0.12345 full scale, with the production seeds 1 and 2. Integrating the triangular density outside ±0.5 LSB gives silence masses 1/8, 3/4, 1/8. Require absolute deviations below 0.005 for these probabilities, mean error in LSB and second moment about 0.25 LSB². Require absolute cross moment below 0.003 LSB². This tests channel decorrelation, not statistical independence for all possible seeds. Also verify the signed grid, repeatability, exact bypass without advancing state and nonfinite handling when enabled. Saturation is excluded from moment bounds.

The standalone Release executable passed against the [public contract](../parameters.json). The module declares no external DSP dependencies. [Native cost and limitations](benchmarks.md).

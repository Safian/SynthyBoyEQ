# SidechainDetector — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/SidechainDetector-build && cmake --build /tmp/SidechainDetector-build && ctest --test-dir /tmp/SidechainDetector-build --output-on-failure`. See integration evidence.

## Qualification on macOS

At 44.1, 48 and 96 kHz, compare five tones from 50 Hz to 12 kHz against the response of the [low cut](../../LowCutFilter/docs/verification.md) and [high cut](../../HighCutFilter/docs/verification.md) sections, whose own tests compare them with the analog curve. Sweep cuts off, HPF alone, LPF alone and both, also with the HPF above the LPF, with and without a linked half-gain stage. Discard 100 ms then measure 100 ms. Absolute amplitude error must stay below 1e-10. An instantaneous peak detector follows the magnitude of the signed tap exactly. An invalid cut must preserve filter state. Nonfinite input must clear it. [DynamicEQ integration](../../DynamicEQ/docs/verification.md) checks band routing and isolation from the audio outputs.

The standalone Release executable passed with the declared dependencies. [Native cost and limitations](benchmarks.md).

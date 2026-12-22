# EnvelopeFollower — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/EnvelopeFollower-build && cmake --build /tmp/EnvelopeFollower-build && ctest --test-dir /tmp/EnvelopeFollower-build --output-on-failure`. See [integration evidence](../../../docs/engineering/host-validation.md).

Adaptive timing tests cover initial attack coefficient, sustained-to-silence release, reset, invalid input and instantaneous RMS. Listening tests and hardware cost remain open.

The shared reference test checks initialization, one-time-constant step, silence hold, reset and invalid update-rate rejection. [Current evidence](../../../docs/engineering/host-validation.md).

## Qualification on macOS

Step tests cover 44.1, 48, 96 and 192 kHz, peak and RMS, manual and adaptive. For the 10 ms attack the independent reference changes exponential segments after ceil(log(2) × fast time × sample rate) samples, with time in seconds. A 20 ms nominal release into silence uses the closed-form decay. Tolerance is 2e-12 per sample. Switching to 5000 ms while holding amplitude must preserve the state within 1e-12. Switching detector domain clears it deliberately. These tests bound detector steps, not audible artifacts of a complete gain path.

The standalone Release executable passed against the [public contract](../parameters.json). The module declares no external DSP dependencies. [Native cost and limitations](benchmarks.md).

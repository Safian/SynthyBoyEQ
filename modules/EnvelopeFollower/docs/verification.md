# EnvelopeFollower — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/EnvelopeFollower-build && cmake --build /tmp/EnvelopeFollower-build && ctest --test-dir /tmp/EnvelopeFollower-build --output-on-failure`. See integration evidence.

Adaptive timing tests cover initial attack coefficient, reset, invalid input and RMS. A full-scale sine of 1 and 9 kHz must read −3.01 ±0.2 dB in RMS mode for five attack/release pairs, manual and adaptive. With 100 ms Release the recovery by 20 dB must be within 10% of manual timing after a 10 ms hit and more than 3.8 times longer after three seconds of a steady level. Listening tests and hardware cost remain open.

The shared reference test checks initialization, one-time-constant step, silence hold, reset and invalid update-rate rejection. The program reference test checks the settling wait, the cumulative start, a pause that leaves the value alone and a lasting quieter level that becomes the new reference. Current evidence.

## Qualification on macOS

Step tests cover 44.1, 48, 96 and 192 kHz, peak, manual and adaptive; RMS has a window step test. For the 10 ms attack the independent reference changes exponential segments after ceil(log(2) × fast time × sample rate) samples, with time in seconds. A 20 ms nominal release into silence uses the closed-form decay, for adaptive timing in its first third. Tolerance is 2e-12 per sample. Switching to 5000 ms while holding amplitude must preserve the state within 1e-12. Switching detector domain clears it deliberately. These tests bound detector steps, not audible artifacts of a complete gain path.

The standalone Release executable passed against the [public contract](../parameters.json). The module declares no external DSP dependencies. [Native cost and limitations](benchmarks.md).

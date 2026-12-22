# Verification

[Executable test](../tests/test.cpp) checks steady-state Bell center boost/cut, unaffected unselected channel, complementary M/S behavior, missing external data, shelf DC/Nyquist endpoints, disabled pass-through and unsupported inputs. Tests use known detector inputs and expected gain law; automatic-threshold tests cover steady reference, abrupt step response, adaptation and silent reset. High-rate modulation and MPC timing are outside this module test.

Transition tests cover activation, unchanged-state preservation, removal and finite output. Integrated allocation, concurrent transaction and sanitizer checks are in [host evidence](../../../docs/engineering/host-validation.md).

## Qualification on macOS

At 48 kHz a 400 Hz stimulus drives a silent stereo signal through the detector alone. Its Listen amplitude must match the independent cut response multiplied by the unity-peak Bell response when linked and by one when free (absolute error below 1e-10). The program output and the unexcited monitor channel remain exactly silent. Both compressor and expander threshold steps match an exponential evaluated at 3 kHz within 1e-10 dB. A 127-sample reconfiguration between manual and adaptive detectors on a pulse train matches independent old and new audio and Listen renders within 1e-13. A second handoff during the fade is rejected. An immediate handoff updates the tap before the next sample.

The standalone Release executable passed with the declared dependencies. [Native cost and limitations](benchmarks.md).

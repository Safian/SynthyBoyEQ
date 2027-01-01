# Verification

[Executable test](../tests/test.cpp) measures the transfer of the running stage at a held gd against H(gs+gd)/H(gs) from 20 Hz to 20 kHz at 44.1 kHz (Bell within 0.01 dB for Q 0.3 to 10, shelves and Tilt Shelf within 0.05 dB up to Q 4), bit-exact rest below the threshold, bounded output while gd jumps across the whole Range at zero attack and release (Q 10, 50 and 5000 Hz), a return time that does not depend on the overshoot, and the refused types. It also checks steady-state Bell center boost/cut, unaffected unselected channel, complementary M/S behavior, missing external data, shelf DC/Nyquist values, disabled pass-through and unsupported inputs. Tests use known detector inputs and expected gain law; automatic-threshold tests cover steady reference, abrupt step response, adaptation and silent reset. High-rate modulation and MPC timing are outside this module test.

Levels, law and gains are in single precision: the tests compare gains and thresholds within 1e-5 dB, and `GainLaw` with `dynamicGainDb` within 2e-5 dB of level.

A steady tone of −18 dB at 50, 130 and 1000 Hz with 10 ms attack must get less than 0.05 dB of automatic correction, both when it starts after silence and when it returns after two seconds of noise-level signal 48 dB below. It used to be cut by the full Range for half a second.

Transition tests cover activation, unchanged-state preservation, removal and finite output. Integrated allocation, concurrent transaction and sanitizer checks are in host evidence.

## Accuracy limit of the table

A wider sweep (Q 0.3 to 10, band 20 Hz to 20 kHz, gs −30 to 24 dB, |gs+gd| up to 30 dB) gave at most 0.00004 dB for Bell. The shelves stay below 0.01 dB up to Q 2 (20 Hz to 16 kHz and above) and 0.05 dB for corners up to 8 kHz. Above Q 4 with a corner from 12 kHz the fitted shelf design itself has corners over the gain, and the blend differs from it by up to 0.15 dB.

Steep bands (6 to 96 dB/oct, corners 20 Hz to 16 kHz, gs −12 to 24 dB, Range −30 to 30 dB): Bell at most 0.05 dB, the shelves 0.05 dB up to Q 2, 0.12 dB at Q 8 and 0.33 dB at Q 20. The executable test holds 24, 60 and 96 dB/oct at 1 kHz to the same limits as the two-pole designs. It also changes only the Stereo Link of a running band: neither channel may lose its reduction.

The same limits hold for the band in one piece against H(gs+gd) (0, 6, 24 and 96 dB/oct). Taking over from a running static filter and handing back to it at gd=0 stays within 1e-6 of that filter (Stereo, Right and Side, linked and at 0 %, 80 Hz, 12 and 96 dB/oct). Without its sidechain the band in one piece is the static filter. Blocks of 1 to 61 samples give the samples of single calls bit by bit. The ARMv7 kernel has its own path for the coefficients; the test executable passed on Key 61 too.

## Qualification on macOS

At 48 kHz a 400 Hz stimulus drives a silent stereo signal through the detector alone. Its Listen amplitude must match the response of the matched detector cuts multiplied by the unity-peak Bell response when linked and by one when free (absolute error below 1e-10). The program output and the unexcited monitor channel remain exactly silent. Both compressor and expander threshold steps match an exponential evaluated at 3 kHz within 1e-10 dB. A 127-sample reconfiguration between manual and adaptive detectors on a pulse train matches independent old and new audio and Listen renders within 1e-13. A second handoff during the fade is rejected. An immediate handoff updates the tap before the next sample.

The standalone Release executable passed with the declared dependencies. [Native cost and limitations](benchmarks.md).

## Edits while reducing gain

A threshold edit of 0.01 dB every 256 samples must leave the output level within 0.1 dB of the untouched band, for Peak and RMS detection in Stereo and Left placement. A change from Peak to RMS and from Left to Stereo must keep the detector reading within 0.01 dB on both channels. The transition oracle takes over the running state in the same way before it runs independently.

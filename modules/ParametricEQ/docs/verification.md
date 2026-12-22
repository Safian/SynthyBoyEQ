# ParametricEQ — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/ParametricEQ-build && cmake --build /tmp/ParametricEQ-build && ctest --test-dir /tmp/ParametricEQ-build --output-on-failure`. Further parameter sweeps, modulation, real-time timing and target tests remain open. See [integration evidence](../../../docs/engineering/host-validation.md).

0.1.6 tests cover scale raw-value retention, identity of a scaled-to-zero Bell, unchanged cut response, rejection of out-of-range scale and stale prepared coefficients, atomic bank rollback and unchanged-plan detection, design-only processing rejection, magnitude-only targets and the analog frequency mapping at Nyquist. See [executed evidence](../../../docs/engineering/host-validation.md).

Audition tests cover unity center gain with signed EQ gain ignored, Side projection, exact return to normal, invalid shape/disabled selection and transition rejection. [Current host evidence](../../../docs/engineering/host-validation.md).

The Release regression computes an impulse DFT directly for each of the ten filter modes at five frequencies from 31.25 Hz to 17 kHz and checks the rendered stereo response against the control model. It compares a 23-sample bank transition against the exact linear mix of two separately processed filter banks. At 48, 96 and 192 kHz, 256 gain/Q updates spaced 16 samples apart with 8-sample fades exercise finite output, channel independence and the analytic Bell center gain. Host-side numerical coverage supplements the existing split, audition, rejected edits and bank rollback checks. The rapid modulation listening check remains separate.

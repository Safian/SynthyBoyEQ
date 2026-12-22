# Changelog

## Unreleased MPC validation build

- Added a Flat Tilt slope dial with a dB/oct readout. The original host parameter indices are preserved. The static Q handle is hidden where Q has no effect.
- Graph drags keep their live feedback and use one Undo step per gesture. Selecting a band asks the MPC host to refresh its readouts.
- Choosing the current filter type closes its list. Changing bands refreshes the filter and dial values for the newly selected band.
- Updated the Studio skin and the [manual captures from MPC XL and Key 61](usermanual.md#eq).
- SDK state loading validates the entire chunk, resets serialized momentary actions before parameter callbacks, and restores the default slope when older projects omit the new parameters.
- The control worker reads the DSP inputs whose host values were written. Offline SDK tests verified two independent Gain lanes, saved-state recall and unchanged measured latency.
- Reduced broadband True Peak overshoot with a longer reconstruction filter and headroom for dither and float rounding. True Peak adds 16 samples of latency.
- The combined ARM64 and ARM32 test archive retains executable modes and has deterministic ZIP metadata.

Active spectral processing under redraw can exceed the 2.90 ms callback interval at 44.1 kHz/128 on both models. See the [measured workloads](plugin/EQEngine/benchmarks/mpc-host.md#deferred-spectral-synthesis) and the remaining native XRUN and timing checks in the release plan.

See the [host validation](docs/engineering/host-validation.md) and [release plan](TODO.md).

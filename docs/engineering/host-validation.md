# Host validation

## Integrated MPC candidate `f113d4a`

An offline build from the commit archive passed 71 Release CTests, 52 independent target configurations and 24 Studio skin tests. The generated skin matched the committed files. The pinned SDK simulator qualified at 44.1 kHz/128 and 48 kHz/512 using the project wrapper for the expected momentary-action resets.

The ARM64 and ARM32 effect binaries and both GPU helpers built successfully. The combined archive passed ZIP integrity and the SDK package validator reported zero errors and its existing MPC Sample knob warning. SHA-256 `6ed3482406d3c22ef17f14982058d71843f8700c98a4331348f11b15808238b1`. Comparing all 297 entries with the [manual capture archive](../../platform/MPC/UI/Compatibility/README.md#studio-skin-manual-captures) found changes only in the two effect binaries. The GPU helpers, TUI and Q-Link maps matched byte for byte. Device qualification of the new binaries remains in the [release plan](../../TODO.md#release-candidate).

## True Peak ceiling correction

The [independent limiter measurements](../../modules/Limiter/docs/verification.md#independent-post-dither-true-peak-check) passed all 243 cases per meter with dither off, 16-bit and 24-bit. The native Release and AddressSanitizer/UndefinedBehaviorSanitizer suites each passed all 71 CTests. The pinned SDK simulator qualified at 44.1 kHz/128 and 48 kHz/512 with the existing check for momentary controls reset on chunk load.

The ARM64 and ARM32 effect and GPU helpers built successfully. The SDK package validator reported zero errors and its existing MPC Sample knob warning. The combined test archive passed ZIP and SHA-256 verification. SHA-256 `ec802404db6689279c9296fb67f5d7aefd1c276d2509aad6530593b3e0e56856`. Target callback cost remains under PERF-01 in the [release plan](../../TODO.md#integration).

## Unreleased offline qualification

The host now exposes 680 parameters. Indices 0–654 retain their identifiers. The Flat Tilt slope uses alias 655 and backing bands 656–679. Older chunks that omit the appended fields restore their defaults. A malformed chunk is rejected before the adapter applies parameters. Valid chunks clear serialized one-shot UI actions before the SDK can notify the control worker.

| Gate | Result |
| --- | --- |
| Native Release and AddressSanitizer/UndefinedBehaviorSanitizer | 71 of 71 CTests passed in each build |
| Standalone target configurations | 52 of 52 passed |
| Native and generated skin, pinned MpcKit scene | Generated skin matched. All 23 production-skin tests and the pinned overlay scene test passed. The CPU renderer composed 17 previews, including all Analyzer modes |
| SDK lifecycle and project-state tests | Persistent data, old and malformed chunks, transient suppression before audio reset, native list events, Undo/Redo, actual audio restoration and reported impulse latency passed |
| Pinned SDK simulator | Qualified at 44.1 kHz/128 and 48 kHz/512, including a 60-second playing render. The stock report flags intentionally reset UI commands in its exact parameter comparison. The [qualification wrapper](../../tools/test-mpc-host-sim.py) accepts only reported zero resets for those action fields and the corresponding aggregate mismatch. The SDK ABI CTest checks the underlying state behavior |
| Combined test package | Separate ARM64 and ARM32 effect/helper builds in two build directories produced byte-identical combined archives. The SDK validator reported zero errors and its existing MPC Sample knob warning. ZIP integrity and the SHA-256 manifest passed |

The combined test archive is `SynthyBoyEQ-0.2.7-mpc-xl-key61-ARM64-ARM32-test.zip`. SHA-256 `ad519432748531a4dfdb7bbf85c25b75985c9b667b21a2f3b3e21f1637399af6`. Device sign-off remains in the [release plan](../../TODO.md).

The [develop Actions run for `52ac602`](https://github.com/Safian/SynthyBoyEQ/actions/runs/50719191025) was blocked before any job step. GitHub's check annotation reported failed account payments or a spending limit.

## 0.2.7 development candidate

The clean CMake Release build on Apple M5 Pro (arm64 macOS, Apple Clang 21.0.0) used the [pinned SDK](../../platform/MPC/SDKAdapter/sdk-pin.json). The generated skin and scene tests used the [pinned MpcKit checkout](../../platform/MPC/SDKAdapter/mpckit-pin.json).

| Gate | Result |
|---|---|
| Project manifests, relative links and duplicate implementation checks | Passed. Clone reports are advisory |
| Packaging, duplicate-check unit tests, UI and generator tests | 45 passed. Committed skin generation matched |
| CTest with the SDK adapter | 71 passed |
| Independent CMake targets with warnings as errors | 52 passed |
| SDK native choice panels | 19 panels, 128 rows, 19 unchanged writes and one state reset passed within CTest |
| Pinned MpcKit overlay scene | Passed, including graph generation and Sketch queue backpressure |
| Pinned SDK host simulator | 20 checks passed at each of 44.1 kHz/128 and 48 kHz/512. Both initial renders produced audio with finite output and peaks of −5.21 and −5.22 dBFS, respectively |
| SDK parameter table and chunk | UID SBEQ, version 207, two inputs and outputs, 655 parameters, all values restored, and resaved chunk byte-identical |

The unmodified simulator renders some short reprepare and in-place passes in silence. Its block-size checks accept finite samples, including silence. A diagnostic copy allowing 100 ms for asynchronous reprepare and measuring 8,192 in-place frames produced audio at both 32 and 512 frames and matched in-place and out-of-place output. The MPC transport and reprepare timing remain open in the [release plan](../../TODO.md#integration).

Continuous validation is defined in the [host CI workflow](../../.github/workflows/host-ci.yml). See the [compatibility audit](../../platform/MPC/UI/Compatibility/README.md) for target evidence.

The [GitHub Actions run for e2c3e7c](https://github.com/Safian/SynthyBoyEQ/actions/runs/50568496818) was rejected before the first step of each job. GitHub reported a billing or spending-limit issue. The table records the local run.

## Release checklist cross-check

The following module references were checked against the passing 0.2.7 CTest and standalone isolation results. Device rendering, input timing and callback cost remain in the corresponding screen and performance checks.

| Contract | Verified evidence |
|---|---|
| Gain and level references | [AutoGain](../../modules/AutoGain/docs/verification.md) covers a tone, generated music, silence, low-level rejection and measurement recall. [LoudnessMeter](../../modules/LoudnessMeter/docs/verification.md) compares integrated loudness and gating with an independent FFmpeg fixture and checks short captures and reset. |
| Dynamic control | [DynamicEQ](../../modules/DynamicEQ/docs/verification.md) covers automatic threshold, linked/free Listen and live reconfiguration. [EnvelopeFollower](../../modules/EnvelopeFollower/docs/verification.md) compares manual/adaptive attack and release with a closed-form reference. [SidechainDetector](../../modules/SidechainDetector/docs/verification.md) compares its filter and detector response and links to the channel-isolation test. |
| Stereo processing and analysis | [StereoProcessing](../../modules/StereoProcessing/docs/verification.md) covers routing, linking, monitor and mono compatibility. [StereoAnalyzer](../../modules/StereoAnalyzer/docs/verification.md) and [PhaseCorrelation](../../modules/PhaseCorrelation/docs/research.md) use independent frequency, energy and phase references. |
| RTA calibration | [RTAAnalyzer](../../modules/RTAAnalyzer/docs/research.md) covers band-edge integration, fractional resolution, rate, weighting and the averaging half-life. |
| Final output | [OutputProcessing](../../modules/OutputProcessing/docs/verification.md) checks processing order, the stereo gain matrix, mono monitoring, sample-peak safety with dither allowance and dry latency alignment. The [independent limiter check](../../modules/Limiter/docs/verification.md#independent-post-dither-true-peak-check) covers final true-peak output. Host compensation remains in the release plan. |
| Graph identity | [MPCGraphInteraction](../../platform/MPC/SDKAdapter/tests/test_graph.cpp) verifies persistent IDs on move, rejection after deletion/reuse and invalidation on recall and A/B changes. The [MpcKit scene test](../../platform/MPC/SDKAdapter/tests/test_mpckit_analyzer.cpp) verifies stale-frame rejection and Sketch queue backpressure. Hardware automation and focus checks remain under the parameter registry. |

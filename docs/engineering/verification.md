# Verification

Define numeric tolerances and parameter domains before implementation. Compare with independent mathematical/reference calculations, impulse, tone, silence, noise, extreme and randomized parameters. Test reset, bypass, sample-rate/block changes and automation. Verify UI mapping, focus, Q-Link, overlays, clipping and teardown on hardware. Host tests do not establish MPC compatibility. Record commit and evidence; no invented passes.

## Report of the built engine

`bash tools/eq-report.sh` measures the engine from outside, through `PluginConfig` and `PresetManager` with a fixed latency budget, 44.1 kHz and 128-sample callbacks, as the MPC adapter drives it. It prints one table per phase mode and one for the other stages, each section in its own process, and exits 1 when a row fails; `--report` prints only. LIMIT marks a miss that no linear-phase filter of that length could avoid: the band has not decayed by 40 dB where the filter ends. The phase modes and filter lengths are the table at the top of [eq-report.cpp](../../tools/eq-report.cpp). The ctest entry `EQReport` only checks that the tool runs. A host computer is measured, not an MPC.

| Rows | Method | Target |
|---|---|---|
| Response | DTFT of the impulse response at 401 log-spaced points from 20 Hz to 20 kHz against the analog curve, where that is above −40 dB | [EQ reference](eq-reference.md#targets): bell 1 dB, shelf 0.25 dB, Flat Tilt 0.3 dB; low cut 0.6 dB, the limit of the accuracy report |
| Delay | Position of the impulse peak against the reported latency, also with the spectral stage, both limiter modes and the oversampled character stage | equal |
| Neutral null | Noise against itself delayed by the reported latency | below −120 dBFS |
| THD+N | Sine of −18 dBFS through a +12 dB bell; everything but the fitted sine | −120 dB (limit of the report) |
| Click | Largest sample step while a live edit takes effect, over the largest step of the steady state before and after. A click below the step of the louder state is not seen | 0.5 dB (limit of the report) |
| Dynamic band | Held at full Range by a threshold far below the sine; stepped sines against the static band with the same gain | Zero Latency: bell 0.01 dB, shelves 0.05 dB. Phase modes, where the static band is another filter than the dynamic one: 0.1 dB, low shelf in Linear Phase 0.25 dB |
| RMS detector | Detector level of the telemetry for a full-scale sine | −3.0 ±0.2 dB |
| Spectral stage | Reduction of a 1 kHz sine in weak noise, in 100 ms windows from 1 to 10 s | at least 1 dB, constant within 1 dB |
| True Peak limiter | 16 times interpolation with a 12-tap Kaiser sinc, the length of the BS.1770 meter. A 96-tap one is shown beside it; on full-band white noise the two differ by several tenths of a dB | at most 0.2 dB over the ceiling |

The drawn curve against the measured one (0.1 dB) is held by [test_host_advanced.cpp](../../platform/MPC/SDKAdapter/tests/test_host_advanced.cpp) in Natural Phase and in Linear Phase with 1023 and 4095 taps, with bands on Stereo, Left and Mid and after a live edit.

## Realtime sanitizer

`bash tools/rtsan.sh` builds `eq-report` with Clang's [RealtimeSanitizer](https://clang.llvm.org/docs/RealtimeSanitizer.html) and runs `--realtime`: every call of the audio owner goes through a `nonblocking` function of the report, so memory requests, locks and blocking system calls below it are reported with their stack. It covers all phase modes the engine accepts with a filled band bank, dynamics, spectral stage, limiter, character and dither; live edits, undo, recall, audition and side-chain listening; structural swaps, host-negotiated latency, sample-accurate automation, non-finite input and reset. Before the run a deliberate allocation has to be reported, so a silent sanitizer does not pass. Apple clang has no such runtime: a Homebrew llvm of version 20 or newer is used, else a Docker image with clang 20. The MPC adapter's own callback code is not part of this run.

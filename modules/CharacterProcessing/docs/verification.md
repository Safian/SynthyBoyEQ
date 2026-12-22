# CharacterProcessing — verification

## Targeted baseline checks

Clean is exact finite-input identity and zero delay; oversampled constant input settles to the defined nonlinear transfer function within 1e-5; warm is more compressed than subtle at a test level; odd symmetry; invalid ratio rejected.

The Release test compares the settled Subtle and Warm outputs at seven input levels from −4 to +4 against the exponential form of the transfer function for 1×, 2× and 4×. Absolute error stays below 1e-5. A 48 kHz, 0.9-amplitude, 11 kHz Warm tone uses coherent spectral projection after 480 warm-up samples. At 2× and 4× the 15 kHz alias is below one tenth of the 1× amplitude, and the 11 kHz fundamental stays within 1% of the 1× amplitude. The live-mode check rejects a change to Clean at 4× and confirms retained history when switching from Subtle to Warm.

[Executable test](../tests/test.cpp) · [Executed host evidence](../../../docs/engineering/host-validation.md).

## Production acceptance

See [remaining tasks](../../../TODO.md), [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

## Coherent host sweep

The Release test executable's `--measure` mode reports mode ordinal, oversampling factor, tone frequency, peak input, RMS level change, THD+N and third-harmonic component relative to the fundamental, all level columns in dB. It settles for 480 samples and measures 2400 coherent samples at 48 kHz on a grid of 1, 7 and 11 kHz, amplitudes 0.1, 0.5 and 0.9 and factors 1×, 2× and 4×. The fixture obtains the fundamental by direct sine/cosine projection and subtracts its power from total mean-square energy. The 11 kHz third harmonic appears at 15 kHz when it aliases.

The 0.9-peak Warm 11 kHz row measured RMS changes of −2.035, −2.061 and −2.061 dB, with folded-third levels of −22.44, −112.61 and −110.66 dBc at 1×, 2× and 4×. This is a relative level measurement on a synthetic tone. Sonic and loudness targets and detailed mode-transition artifacts still need separate acceptance criteria.

## Live Subtle and Warm transitions

The Release fixture runs the live processor and two steady-mode references on the same 48 kHz, 1 kHz sine. Each trial warms up for 480 samples, switches at one of the 48 tone phases and measures the next 240 samples. The step is the absolute difference between consecutive output samples. The excess step is the amount by which it exceeds the larger step of the two steady references at the same sample phase. The settling count is the earliest sample offset after which the live output stays within `1e-8` of the destination reference for the rest of the window. Level change is the destination-to-source steady RMS ratio over the final tone period. Values in the table are the worst measured phase and direction at 0.9 peak input, with the level change shown for Subtle → Warm.

| Factor | Unchanged latency (samples) | RMS change (dB) | Peak step | Peak excess step | Settling (samples) |
|---:|---:|---:|---:|---:|---:|
| 1× | 0 | −1.824 | 0.2151 | 0.2063 | 0 |
| 2× | 32 | −1.824 | 0.1672 | 0.1565 | 32 |
| 4× | 32 | −1.824 | 0.1505 | 0.1387 | 32 |

At 0.1 peak input, the level change was −0.029 dB, peak excess step was at most 0.000426 and the oversampled cases settled in 31 samples. Warm → Subtle reversed the level change. Release results on Darwin arm64, Apple Clang 21. The pulse-like step at high drive and the steady level change are separate quantities to check during listening at matched level and during native automation on both MPC models.

From the project root:

```sh
cmake -S modules/CharacterProcessing -B build-local/character-host -DCMAKE_BUILD_TYPE=Release
cmake --build build-local/character-host --target test_CharacterProcessing
build-local/character-host/test_CharacterProcessing --measure-transitions
```

# CharacterProcessing — verification

## Targeted baseline checks

Clean is exact finite-input identity and zero delay; oversampled constant input settles to the defined nonlinear transfer function within 1e-5; warm is more compressed than subtle at a test level; odd symmetry; invalid ratio rejected.

The Release test compares the settled Subtle and Warm outputs at seven input levels from −4 to +4 against the exponential form of the transfer function for 1×, 2× and 4×. Absolute error stays below 1e-5. A 48 kHz, 0.9-amplitude, 11 kHz Warm tone uses coherent spectral projection after 480 warm-up samples. At 2× and 4× the 15 kHz alias is below one tenth of the 1× amplitude, and the 11 kHz fundamental stays within 1% of the 1× amplitude. The live-mode check rejects a change to Clean at 4× and confirms retained history when switching from Subtle to Warm.

[Executable test](../tests/test.cpp) · Executed host evidence.

## Production acceptance

See remaining tasks, [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

## Coherent host sweep

The Release test executable's `--measure` mode reports mode ordinal, oversampling factor, tone frequency, peak input, RMS level change, THD+N and third-harmonic component relative to the fundamental, all level columns in dB. It settles for 480 samples and measures 2400 coherent samples at 48 kHz on a grid of 1, 7 and 11 kHz, amplitudes 0.1, 0.5 and 0.9 and factors 1×, 2× and 4×. The fixture obtains the fundamental by direct sine/cosine projection and subtracts its power from total mean-square energy. The 11 kHz third harmonic appears at 15 kHz when it aliases.

The 0.9-peak Warm 11 kHz row measured RMS changes of −2.035, −2.061 and −2.061 dB, with folded-third levels of −22.44, −112.61 and −110.66 dBc at 1×, 2× and 4×. This is a relative level measurement on a synthetic tone. The targets are in the [feature](feature.md#targets).

## Live Subtle and Warm transitions

A change of mode moves the drive over 1024 input samples (23 ms at 44.1 kHz). The test switches a 1 kHz sine at each of its 48 phases and compares the live output with both steady modes. The excess step is how far a step between two output samples goes beyond the larger step of the steady references. 48 kHz, 0.9 peak input, worst phase and direction:

| Factor | Latency (samples) | RMS change, Subtle → Warm (dB) | Peak excess step | Settled after (samples) |
|---:|---:|---:|---:|---:|
| 1× | 0 | −1.824 | 0.0000069 | 1024 |
| 2× | 47 | −1.824 | 0.0000069 | 1061 |
| 4× | 53 | −1.824 | 0.0000069 | 1065 |

The hard switch before 2027-01-01 had an excess step of 0.14 to 0.21 at this level, which is a click. The test allows 0.001 and covers a change back in the middle of the fade.

From the project root:

```sh
cmake -S modules/CharacterProcessing -B build-local/character-host -DCMAKE_BUILD_TYPE=Release
cmake --build build-local/character-host --target test_CharacterProcessing
build-local/character-host/test_CharacterProcessing --measure-transitions
```

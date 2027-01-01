# Advanced signal chain — host baseline

[Public API](../include/SignalChain/SignalChain.h) · [CMake target](../CMakeLists.txt) · [Tests](../tests/test.cpp).

Dependencies: [ParametricEQ](../../../modules/ParametricEQ/README.md), [PhaseProcessing](../../../modules/PhaseProcessing/README.md), [SpectralDynamics](../../../modules/SpectralDynamics/README.md), [CharacterProcessing](../../../modules/CharacterProcessing/README.md), [LookaheadBuffer](../../../modules/LookaheadBuffer/README.md). The [EQEngine](../../EQEngine/README.md) owns the dynamic bank and [OutputProcessing](../../../modules/OutputProcessing/README.md).

## Serial composition

Input gain → the selected static phase path → manual dynamic EQ bank → optional stereo spectral stage → character/oversampling → output/stereo/limiter/quantization/bypass. Internal detectors use post-input-gain, pre-static-EQ samples; detector inputs are delayed by the reported delay of the phase stage when enabled. External stereo samples are delayed equally; a missing bus remains missing for the detector, not a synthetic valid signal. Delay buffers contain zero when the input is missing. This is a fixed serial baseline, not a unified per-band phase/dynamics engine.

## Stopped configuration

`AdvancedConfig` references the public module configurations. `linearPhaseTaps=0` selects IIR; an odd nonzero FIR length up to 16383 selects a design sampled from the stopped EQ target on a 65536-point grid. Every stereo placement is supported, see [stereo routing](#stereo-routing-of-the-phase-modes). The [FIR designer](../../../modules/PhaseProcessing/docs/implementation.md) owns the response approximation. `spectralFFT=0` disables the spectral stage, otherwise use the validated FFT size; the paired API delegates stereo linking and automatic modes to [SpectralDynamics](../../../modules/SpectralDynamics/README.md). The character mode owns its oversampling behavior. Validate before replacing the prepared chain; bad settings do not partially change it. Allocations occur outside processing. Changing the phase mode or its length requires stopped reconfiguration; the static target can change while playing, see [edits](#edits-while-playing). No dynamic linear-phase claim or host phase-quality mapping.

## Latency and bypass

Add static FIR delay (when selected), spectral frame delay (when selected), and character delay. The chain delays the original dry signal by this sum; the output stage adds its limiter delay to the dry branch. `EQEngine::latency()` reports the total. Wet-only frequency-dependent phase is not canceled by delaying the dry branch; bypass crossfade may exhibit cancellation with nontrivial filters. Latency-changing setup is stopped-only and discards old DSP histories. No host delay-compensation negotiation, seamless live mode changes, is implemented.

## Decisions and limitations

The FIR stage is the [partitioned convolver](../../../modules/PhaseProcessing/docs/implementation.md#convolution) and spectral processing uses its own module, without a second algorithm or GPU implementation. These are development baselines, not confirmed MPC performance targets. Character and spectral mode choices are provisional developer controls; do not expose as released UI. Analyze callback hop bursts and FIR complexity on target hardware before final quality selection. See [verification](verification.md).

## Natural Phase

`naturalPhaseTaps` (33 to 255, mutually exclusive with `linearPhaseTaps`) runs every band as its matched [ParametricEQ](../../../modules/ParametricEQ/README.md) sections, exact in the bass, followed by a short FIR towards the analog prototype. The FIR is the ratio of `analogResponse` to `preparedResponse`, magnitude and phase, designed on a 4096-point grid with a delay of `naturalDelay(taps)` = min(64, taps/2) samples, which `phaseLatency` reports. With one stereo basis the two filters are the products of the band ratios per component; with both bases they are analog matrix times the inverse digital matrix. Where that inverse does not exist (a notch or a cut zero on one basis), the product of the band ratios stands in. Below -40 dB the correction fades to 1, and above 0.45 fs its phase turns to 0, so accuracy is stated up to 0.45 fs only. Fraction and Brickwall cuts need linear phase.

On the Mac host at 44.1 kHz, single bands of every type and two mixed routings, 129 taps: at most 0.09 dB and 0.6 degrees up to 18 kHz at levels above -20 dB; 65 taps: 0.27 dB.

## Blocks

The sections of both phase modes run band by band over up to 128 samples, as the bands of Zero Latency do, and the FIR takes the result sample by sample. A block ends where the FIR starts to ramp, so the sections begin to change at that sample. Outside of a change the output does not depend on the length of the blocks.

## Edits while playing

`preparePhase` designs a complete `PhaseBank` on the control owner, `submitPhase` hands it over, and no other bank is accepted until the old one is retired. The sections are staged in one running [ParametricEQ](../../../modules/ParametricEQ/README.md), so compatible ones keep their state and glide, and the FIR is exchanged on the [shared input history](../../../modules/PhaseProcessing/docs/implementation.md#convolution). The sections start with the FIR and take turns: at most four fade at a time, 5 ms each, because a fade runs a band twice. Until the last one has changed, the FIR of Natural Phase already corrects for the new bank, so for about 30 ms the response is between the old and the new one. The next bank waits for the last section. With more than 1024 taps the ramp starts 512 to 1024 samples after the exchange is accepted. Linear phase runs its all-pass sections behind the FIR, so the FIR history does not depend on them.

The design of a linear-phase filter with 16383 taps takes about 80 to 110 ms on Key 61. `preparePhase` therefore calls `between`, if given, before each of the 129 parts of 256 bins and before each transform. The MPC adapter empties the analyzer queue there (`PresetManager::duringDesign`), which holds 93 ms. The callback runs on the control owner and must not commit an edit.

`phaseBank()->response` returns the 2x2 response of the finished stage, without its delay, at the frequencies the caller supplies. It is the curve for the graph, control owner only. Neither the design nor the response keeps more than the targets of the filters at the length of the grid; the products of the bands are worked out for 256 bins at a time, and the transforms are [split](../../../modules/PhaseProcessing/docs/implementation.md#design), because audio shares the cache.

A spectral frame of 8192 points takes a third of a 128-sample callback of Key 61. `room(samples)` tells whether work that starts now is over before the next frame, and is false in the callback of a frame and the one after it. The FIR exchange and the sections wait for it, and so do the changes of bands and limiter in [EQEngine](../../EQEngine/README.md). Below a hop of 2048 samples, or when the host blocks leave no such gap, nothing waits.

The advanced spectral stage uses the paired API from [SpectralDynamics](../../../modules/SpectralDynamics/README.md), which owns the linking behavior. Configuration remains stopped-only.

0.2.0: the paired spectral stage receives the external detector inputs after the existing phase-delay alignment; the [SpectralDynamics](../../../modules/SpectralDynamics/README.md) owner defines its availability and gain semantics. Changes of the whole setting are orchestrated by [PresetManager](../../PresetManager/README.md), not by mutating this chain during audio processing.

## 0.2.1 integration contract

The configured character latency is invariant on the direct event path. Prepared spectral updates and compatible character changes are forwarded to their owning modules; topology changes use the [PresetManager](../../PresetManager/README.md) transition contract.

## Stereo routing of the phase modes

Each band is a 2x2 matrix per frequency, and the ordered product of these matrices is the target of one FIR stage, so the added latency does not depend on the routing:

| Placements in use | FIR filters |
|---|---:|
| Stereo with Left and Right | 2, on Left and Right |
| Stereo with Mid and Side | 2, on Mid and Side |
| Left or Right together with Mid or Side | 4, the full matrix |

Linear phase uses the analog magnitude of each band. An all-pass band has no magnitude effect, so it runs as its IIR filter behind the FIR stage and keeps its phase shift. This is exact while it commutes with the other bands. A Left, Right, Mid or Side all-pass among bands of the other basis does not: it moves signal between Mid and Side or Left and Right. There its response is part of the matrix at its slot position, and in linear phase the four filters are then centred but not symmetric. An all-pass impulse longer than the filter is truncated. The cost of the phase modes on the devices is not measured, see PERF-01.

[Pro-Q 4](https://www.fabfilter.com/help/pro-q/using/stereo) also offers per-band placement in linear phase. [ZL Equalizer](https://github.com/ZL-Audio/ZLEqualizer/blob/main/source/zlp/stereo_fir_processor.hpp) mixes per-placement responses in one FIR stage. Both consulted 2026-12-26; no code was copied.

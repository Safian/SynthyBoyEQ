# Advanced signal chain — host baseline

[Public API](../include/SignalChain/SignalChain.h) · [CMake target](../CMakeLists.txt) · [Tests](../tests/test.cpp).

Dependencies: [ParametricEQ](../../../modules/ParametricEQ/README.md), [PhaseProcessing](../../../modules/PhaseProcessing/README.md), [SpectralDynamics](../../../modules/SpectralDynamics/README.md), [CharacterProcessing](../../../modules/CharacterProcessing/README.md), [LookaheadBuffer](../../../modules/LookaheadBuffer/README.md). The [EQEngine](../../EQEngine/README.md) owns the dynamic bank and [OutputProcessing](../../../modules/OutputProcessing/README.md).

## Serial composition

Input gain → the selected static phase path → manual dynamic EQ bank → optional stereo spectral stage → character/oversampling → output/stereo/limiter/quantization/bypass. Internal detectors use post-input-gain, pre-static-EQ samples; detector inputs are delayed by the FIR's reported group delay when enabled. External stereo samples are delayed equally; a missing bus remains missing for the detector, not a synthetic valid signal. Delay buffers contain zero when the input is missing. This is a fixed serial baseline, not a unified per-band phase/dynamics engine.

## Stopped configuration

`AdvancedConfig` references the public module configurations. `linearPhaseTaps=0` selects IIR; an odd nonzero FIR length selects a design sampled from the stopped EQ target's common stereo magnitude. Only enabled stereo-common bands are supported in this phase path; reject active L/R/M/S routing and all-pass, which cannot be represented by this scalar magnitude design. The existing FIR designer owns the response approximation. `spectralFFT=0` disables the spectral stage, otherwise use the validated FFT size; the paired API delegates stereo linking and automatic modes to [SpectralDynamics](../../../modules/SpectralDynamics/README.md). The character mode owns its oversampling behavior. Validate before replacing the prepared chain; bad settings do not partially change it. Allocations occur outside processing. Changing the phase mode or its static target requires stopped reconfiguration. No dynamic linear-phase claim or host phase-quality mapping.

## Latency and bypass

Add static FIR delay (when selected), spectral frame delay (when selected), and character delay. The chain delays the original dry signal by this sum; the output stage adds its limiter delay to the dry branch. `EQEngine::latency()` reports the total. Wet-only frequency-dependent phase is not canceled by delaying the dry branch; bypass crossfade may exhibit cancellation with nontrivial filters. Latency-changing setup is stopped-only and discards old DSP histories. No host delay-compensation negotiation, seamless live mode changes, is implemented.

## Decisions and limitations

Direct FIR convolution and spectral processing use existing modules, without a second algorithm or GPU implementation. These are development baselines, not confirmed MPC performance targets. Character and spectral mode choices are provisional developer controls; do not expose as released UI. Analyze callback hop bursts and FIR complexity on target hardware before final quality selection. See [verification](verification.md).

## 0.1.6 static phase selection

`naturalPhaseTaps` selects the causal analog-magnitude design provided by [PhaseProcessing](../../../modules/PhaseProcessing/README.md), mutually exclusive with `linearPhaseTaps`. The stopped [ParametricEQ](../../../modules/ParametricEQ/README.md) supplies the magnitude targets. Common-stereo non-all-pass configurations are supported; mode-specific invalid combinations are rejected before replacing the chain. For fractional cut and Brickwall the linear-phase path consumes the magnitude-only target bank, using the finite symmetric FIR. Never enter the IIR path while the bank is in design-only mode. The actual FIR response may differ from the displayed target; full realized-response presentation remains open. The natural-phase candidate contributes no fixed sample delay; detector/phase relation is frequency-dependent. Changes to static target or phase configuration still require stopped design. No latency-changing live recall.

The advanced spectral stage uses the paired API from [SpectralDynamics](../../../modules/SpectralDynamics/README.md), which owns the linking behavior. Configuration remains stopped-only.

0.2.0: the paired spectral stage receives the external detector inputs after the existing phase-delay alignment; the [SpectralDynamics](../../../modules/SpectralDynamics/README.md) owner defines its availability and gain semantics. Full-engine live changes are orchestrated by [PresetManager](../../PresetManager/README.md), not by mutating this chain during audio processing.

## 0.2.1 integration contract

The configured character latency is invariant on the direct event path. Prepared spectral updates and compatible character changes are forwarded to their owning modules; topology changes use the [PresetManager](../../PresetManager/README.md) transition contract.

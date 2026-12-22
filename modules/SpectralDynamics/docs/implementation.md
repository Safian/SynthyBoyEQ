# SpectralDynamics — baseline implementation

Mono streaming STFT baseline. Fixed 50% overlap, square-root Hann on analysis and synthesis, per-bin envelope and signed dynamic gain from [EnvelopeFollower](../../EnvelopeFollower/README.md) and [DynamicsGainComputer](../../DynamicsGainComputer/README.md). Low/high frequency mask and threshold tilt. Allocation only on construction; configure/reset on owner while stopped. Gain snapshot is owner-thread-only.

[Public API](../include/SpectralDynamics/SpectralDynamics.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

Automatic tilt and full per-band composition are absent. The display snapshot aggregates the latest completed STFT stage into 96 logarithmic intervals. Each interval shows the signed correction with the largest absolute gain across both channels after smoothing. Raw bins remain on the processing thread. This is stage gain, not the wet/dry output level. Automatic threshold/range candidates are described below. Stereo channels are composed by [SignalChain](../../../plugin/SignalChain/README.md); its delay/routing policy is the integration authority. Target hop timing is tracked under PERF-01, and threshold calibration is for isolated coherent tones, not broadband loudness.

No optimality or hardware claim.

## 0.1.6 density candidate

Density is a normalized frequency-selectivity control ([parameter contract](parameters.md)). It selects an interpolated radius of a symmetric bin-neighborhood dB-gain average within the active band. High density preserves individual-bin gains. Use one preallocated prefix sum for constant-time box averages per bin and then apply the final bounded gain to conjugate pairs. No processing allocation; zero-range reconstruction is preserved. The bandwidth in Hz changes with FFT size/sample rate; a perceptual/log-frequency neighborhood remains a candidate for comparison. No frequency-domain sidechain or automated density claim.

## Linked stereo mode

`processStereo` optionally uses the maximum coherent bin magnitude of both channels before the shared envelope and gain computation. Both channels receive identical per-bin gain. The pair must be constructed, configured and reset together on the stopped owner; the left instance owns linked detector history. Independent mode remains the default specified in the [parameter schema](../parameters.json). The [SignalChain](../../../plugin/SignalChain/README.md) calls the paired API. No new allocations in the paired processing path; no live linking transition or host deadline guarantee.

Optional auto timing delegates to [EnvelopeFollower](../../EnvelopeFollower/README.md) at the existing frame rate (Fs/hop). The timing mode is independent of the threshold/range modes below; tilt remains manual. Both linked and independent paths use the same envelope law.

## 0.1.9 automatic threshold and range

The per-bin reference and exponential mean reuse [EnvelopeFollower](../../EnvelopeFollower/README.md). See [mathematics](mathematics.md) for the threshold and cap law and [parameters](../parameters.json) for provisional constants. Each bin's reference and requested-gain mean are preallocated; coefficients are prepared at the frame rate, not in the audio callback. Configuration/reset clears these estimators. In linked mode the shared detector and gains also share the left instance's estimators. Manual threshold and signed range remain stored. Auto range limits the raw correction before neighborhood smoothing; the global signed manual range remains the hard final bound. Both flags default off and are persisted by [PluginState](../../../plugin/PluginState/README.md). These are initial algorithms, not reverse-engineered commercial behavior; performance, musical behavior, startup adaptation and alternative robust estimators remain research tasks. No live spectral reconfiguration.

## 0.2.0 external spectral detector

The optional external source has its own preallocated time ring and FFT bins. The external bin amplitudes drive the existing threshold/range/timing law; gains multiply the program bins only. A complete valid detector frame is required, otherwise use unity gain and reset adaptation after source loss. Linked mode uses the maximum external magnitude per bin; independent mode uses its corresponding external channel. Previously generated overlap-add contributions can persist until their window expires; reconnect requires a valid frame. The [SignalChain](../../../plugin/SignalChain/README.md) supplies phase-delay-aligned external samples. Host external-bus discovery, latency and production-quality verification remain open.

## 0.2.1 integration contract

Prepared spectral controls are scheduled without audio-thread allocation and installed at the next STFT frame; last pending event wins. Detector mode/automatic mode changes reset incompatible histories; stereo-linked processing applies both channels coherently. External samples are buffered even when the internal detector is selected. Structural FFT configuration stays prepared off audio. See [engine contract](../../../plugin/EQEngine/docs/implementation.md).

## Packed FFT execution

Analysis uses the shared [packed real FFT](../../FFT/docs/implementation.md). As the final samples for each group arrive, it windows the input pairs and runs the first two available radix-four stages in the spectrum storage. The remaining stages and the in-place real split run at the original hop. Sidechain groups follow the same schedule, including when a detector change has been queued. The inverse real split writes directly in bit-reversed order. Detector storage covers only the nonnegative bins. Each bin stores its own envelope state and uses the channel's prepared peak coefficients. Detector level and signed gain conversions use precomputed anchors and short polynomial residuals in double precision. The automatic reference applies the standard log at its silence boundary to preserve the threshold decision.

Two alternating frames retain the inverse FFT result or record unity gain. The stream applies the synthesis windows in sections of at most 64 samples as the two overlapping contributions become due. Unity sections use the existing delayed input history. The scratch for an expired frame is reused at the next hop, and the reported latency stays N samples. For 8192-sample frames the last two inverse radix-four stages are independent by column. The first output row finishes and normalizes its columns in the same sections, which also makes those columns ready for all later rows. This shifts work out of the hop while keeping the gain decisions, sample order and frame boundaries.

# SpectralDynamics — implementation

Mono streaming STFT resonance control with a paired stereo call. Square-root Hann on analysis and synthesis, without weight at its two ends for long frames ([slack](#real-time-work)), four frames per FFT length (hop N/4), N samples of latency. Allocation only on construction; configure and reset on the owner while stopped; the gain snapshot is owner-thread-only.

[Public API](../include/SpectralDynamics/SpectralDynamics.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md) · [Parameters](../parameters.json)

## Detector and gain

The gain law runs on [points](mathematics.md#gain): every bin at low frequencies, steps of about 1/89 octave above bin 255, with a straight line between them. At 8192 samples that is 646 points for 4097 bins. Every point reads the power of a 1/6-octave band around it, at least three bins wide, from one prefix sum over the current frame. The reading is calibrated so that a full-scale sine is 0 dB at every FFT length. The manual threshold compares this level, plus tilt. A band of constant relative width reads pink noise flat, so tilt 0 triggers evenly on such material.

The adaptive threshold compares the band with the mean power of the rest of its one-octave neighbourhood in the same frame. It has no memory: a steady resonance stays reduced, and there is no start-up adaptation.

The gain law is the soft-knee curve of [DynamicsGainComputer](../../DynamicsGainComputer/README.md) (6 dB). Attack and release of [EnvelopeFollower](../../EnvelopeFollower/README.md) act on the reduction in dB, at the frame rate. Auto Range limits the requested reduction to the excess over the neighbourhood plus 3 dB, before attack and release. Density widens each cut to both sides without changing its depth. Low and High limit the process range with a one-third-octave edge; an end at its default is open.

## Live controls

Prepared controls are installed at the next frame; the last pending event wins. `delta` outputs the aligned dry signal minus the processed one. `bypass` removes the correction while the detector keeps running. Both change from frame to frame, so the overlapping windows fade between the two states. A change of the detector source or of stereo linking clears the envelopes.

## Stereo linking and external detector

`processStereo` with linking takes the larger bin power of both channels, computes one gain and applies it to both. The pair must be constructed, configured and reset together; the left instance owns the linked envelope. The optional external source has its own time ring and bins. It needs a complete valid frame, otherwise the gain is unity and the envelopes are cleared. External samples are buffered even while the internal detector is selected.

## Invalid input

A non-finite program sample counts as zero and finite samples are bounded to ±1e9, so no frame can overflow. No state is lost.

## Real-time work

Analysis uses the shared [packed real FFT](../../FFT/docs/implementation.md). While the last quarter of a frame arrives, which is the whole hop at N/4, the input pairs are windowed and the first two radix-four stages run in the spectrum storage. The first and last N/64 samples of a frame of 2048 points or more have no weight ([window](mathematics.md)). So the frame can be analysed from N/64 samples before its end, and its output is due N/64 samples after it. The remaining work is done in seven steps across these 2N/64 samples: the forward transform of each channel, the gains, and the inverse of each channel. At 8192 points that is 256 samples, with a step every 32 samples. The delay stays N. Shorter frames are done at the boundary in one piece. Frames keep their inverse result or a unity mark and are windowed in sections of at most 64 samples as they become due. At 8192 points the last two inverse stages run by column with the first output sections.

The work of a large transform is spread in the same way in the time-distributed transforms of partitioned convolution ([references](references.md)).

`untilFrame` tells the audio owner how many samples are left to the next frame, so that other stages can keep their own work away from it. A 128-sample callback holds at most one frame boundary for N of 512 and above, with both overlap settings.

## Overlap setting

`SYNTHYBOY_SPECTRAL_OVERLAP` (compile definition and CMake cache entry) is 4 by default; 2 is selectable. The constructor takes the same value as an optional third argument. Latency is N with both.

Estimated floating-point operations for a linked stereo pair: two forward and two inverse real transforms of about 5(N/2)log2(N/2)+3.5N each, about 6N of windowing and bin scaling, about 60 per point for the gain and about 10 per bin for the prefix sum and the line between the points. These are estimates from the algorithm, not instruction counts.

| N | per frame | per second at 44.1 kHz, overlap 2 | overlap 4 |
| ---: | ---: | ---: | ---: |
| 512 | 69 k | 12 M | 24 M |
| 2048 | 280 k | 12 M | 24 M |
| 8192 | 1.2 M | 13 M | 26 M |

See [benchmarks](benchmarks.md) for host and target timings.

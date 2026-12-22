# SpectralDynamics — research and alternatives

Initial investigation: Compare STFT window/hop configurations; test reconstruction and latency.

The optimized CPU baseline and device data are recorded in the [MPC benchmark](../../../plugin/EQEngine/benchmarks/mpc-host.md#partitioned-convolution-and-limiter-follow-up). See [implementation](implementation.md), [verification](verification.md) and [references](references.md).

Compare the bounded prefix-sum box neighborhood against frequency-log/critical-band kernels and median or robust estimators; evaluate transient preservation, bin leakage, FFT-size invariance and tonal suppression. The chosen candidate is a first working control, not a demonstrated optimum.

The automatic threshold and range candidates use the shared slow reference and bounded correction law; compare robust quantile/median reference estimates and perceptually weighted adaptive caps, especially for transients, low-frequency resolution, onset adaptation and CPU bursts. See [mathematics](mathematics.md).


## Real-time FFT scheduling

The current 8192-point transform runs at a 4096-sample hop and reports an 8192-sample spectral delay. The remaining deadline problem is the work due within a single audio callback. At 44.1 kHz/128 the active spectral fixture recorded 4.41 ms p99 callback CPU on Key 61 and 3.90 ms on XL for a 2.90 ms period.

- **Scheduled CPU FFT.** Signalsmith Linear exposes independent steps for analysis and synthesis. Signalsmith Stretch schedules those steps over time and reports one additional interval for that configuration. For SynthyBoyEQ the schedulable work also includes bin-envelope/gain updates and overlap-add. A fixed work budget can keep stages on the existing audio thread with prepared scratch storage. Extra delay and its dry, detector, display and host compensation need to be accounted for together. [Signalsmith Linear STFT](https://github.com/Signalsmith-Audio/linear/blob/main/stft.h) · [Signalsmith Stretch split computation](https://github.com/Signalsmith-Audio/signalsmith-stretch#split-computation)
- **Faster CPU kernel at the existing delay.** Compare an optimized, preplanned real transform with the current packed double kernel. ARMv7 Advanced SIMD supports single precision, while AArch64 also supports double precision. An FP32 option needs an independent reconstruction and active-gain error check for sidechain, linked stereo, automation and all supported sizes. The callback comparison has to include gain and overlap-add. [Arm ACLE, section 5.5.6](https://documentation-service.arm.com/static/5f7b826ed3be967f7be46d22#page=26) · [PFFFT real transform API](https://github.com/marton78/pffft/blob/master/include/pffft/pffft.h)
- **Asymmetric analysis/synthesis.** A shorter synthesis window can free latency budget for scheduling while retaining a longer analysis window. The unchanged-spectrum reconstruction condition and behavior under active time-varying gain are separate properties. A replacement needs tests for transients, frequency leakage, attenuation and the minimum-frequency behavior before it can substitute for this EQ's root-Hann WOLA. [Mauler and Martin, EUSIPCO 2007](https://www.eurasip.org/Proceedings/Eusipco/Eusipco2007/Papers/A2L-D02.pdf)
- **Time-distributed convolution.** Published work demonstrates that a long transform can be decomposed into smaller pieces scheduled across callbacks. The FIR's filter coefficients are known ahead of time. The spectral dynamics gain depends on its current input frame, so the existing FIR partition lead time cannot be assumed for this path. [Battenberg and Avizienis, DAFx 2011](https://ericbattenberg.com/school/partconvDAFx2011.pdf)

## GPU feasibility

Both target Mali families have an OpenGL ES 3.1 path through Panfrost. GLFFT provides real and dual complex compute-shader transforms and reports testing a Mali-T760. This permits an isolated probe of the device driver and shader timing. [Mesa Panfrost support](https://docs.mesa3d.org/drivers/panfrost.html) · [GLFFT supported platforms](https://github.com/Themaister/GLFFT#platform-support)

| Candidate GPU workload | Fit for this EQ |
| --- | --- |
| Display analyzer FFT and spectrogram operations | Results can stay on the GPU. Late display frames can be dropped or superseded. Establish renderer CPU savings under redraw. This runs outside the audio callback and has a different deadline. |
| 8192-point audible spectral stage | Parallel operations include transforms, bin math and overlap-add. Keeping all of them on the GPU avoids intermediate round trips. The finished audio still needs to reach the CPU before its output deadline. Try this in an isolated compute context with an explicit output interval. |
| Sample-by-sample limiter and short stateful filters | Each output depends on recent history and a CPU-side signal chain. Benchmark the whole interval before considering a transfer of small blocks. The limiter's measured CPU path preserves double precision and the verified ceiling. |

An 8192-sample FP32 stereo frame occupies 64 KiB in the time domain. An unpacked half spectrum occupies 65,552 bytes. Returning the bins to the CPU for gain calculation and sending them back for inverse FFT adds another round trip. Keeping the envelope, gain, inverse FFT and overlap-add together on the GPU is the path to compare for the audible effect.

For a GPU audio probe, record stereo input availability, submission, fence completion and CPU-visible output separately. Measure p99 and max under idle and active redraw, across both devices, one/two instances and cold submission. Keep driver calls and waits on a non-audio worker. A bounded handoff carries timestamps and counts late results at the audio boundary. Include file-free runtime diagnostics, error against the double reference, and measured XRUNs in a live integration test. [OpenGL ES 3.1 specification, Sync Objects and Compute Shaders](https://registry.khronos.org/OpenGL/specs/es/3.1/es_spec_3.1.pdf) · [PortAudio audio callback contract](https://files.portaudio.com/docs/v19-doxydocs/portaudio_8h.html)

### MPC round trip under active drawing

The isolated GLFFT probe used upstream commit `c1b35007b0a6b91309f51f39e1056c79d7c800d5` and an independent surfaceless OpenGL ES 3.1 context. Each iteration uploaded two 8192-sample FP32 channels from the CPU, computed a real FFT and normalized inverse per channel, waited on a GPU fence, then mapped and copied both channels back to CPU memory. Shader creation and allocation were outside the timed interval. The test excluded the spectral gain calculation and overlap-add.

Both MPCs ran at 44.1 kHz with a 128-sample native ALSA period. Each device completed three runs of 200 measurements after 10 warm-up hops per run. Submissions were scheduled 4096 samples (92.88 ms) apart. A sequence of MIDI notes sustained the legitimate overlay workload. A fresh overlay status with the same helper PID and advancing frame count throughout each run, plus a composited screenshot with changed graph pixels, verified redraw.

| Device | Active view and observed helper rate | Panfrost renderer | Median | p99 | Maximum | Over 2.90 ms |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| MPC XL | SynthyBoyEQ main graph with analyzer, 51.8–54.7 frames/s | Mali-G610, Mesa 24.3.4 | 3.675 ms | 5.705 ms | 6.792 ms | 561/600 |
| MPC Key 61 | SynthyBoy PLAY graph animation, 30.0–30.1 frames/s | Mali-T760, Mesa 24.0.7 | 3.542 ms | 6.413 ms | 9.234 ms | 599/600 |

The table measures from the start of the upload through the CPU copy. Including wake-up delay from the scheduled start, the maximum was 6.949 ms on XL (590/600 over) and 9.346 ms on Key 61 (599/600 over). Maximum absolute round-trip sample error against the input was 1.255 × 10⁻⁵ on XL and 4.768 × 10⁻⁷ on Key 61, both within the probe's 2 × 10⁻⁵ tolerance. The [per-hop timing data](../../../plugin/EQEngine/benchmarks/results/mpc-0.2.7-gpu-fft-8192.csv) gives cumulative times to GL submission, fence signal and readback, followed by wake-up delay and scheduled readback. The measured round trip exceeds the single-period budget on both devices. A pipelined GPU design with extra buffering would require its own latency and live XRUN qualification.

A pinned PFFFT v1.3.2 CPU comparison also passed direct-bin, round-trip and nonuniform shaping checks against the current double transform. The largest normalized output difference was (4.18 \times 10^{-7}) for round-trip and (3.24 \times 10^{-7}) for the shaped fixture on native arm64. This is a transform comparison. The production loop also has per-bin control, windowing and phase work. [Pinned PFFFT source](https://github.com/marton78/pffft/tree/74d3570c5f291814454447888ae6bcc4d986b4e3)

Published GPU audio results show feasible spectral workloads and measurable transfer/launch costs on their test platforms. The GPU and driver combination, shader residency and display contention need direct MPC measurements. [Lazzarini et al., DAFx 2014](https://www.dafx14.uni-erlangen.de/papers/dafx14_victor_lazzarini_streaming_spectral_proces.pdf) · [Skare and Dahl, DAFx 2024](https://dafx.de/paper-archive/2024/papers/DAFx24_paper_56.pdf)

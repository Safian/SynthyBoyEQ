# MPC callback workload

[Benchmark policy](../../../docs/engineering/benchmarks.md) · [SDK pin](../../../platform/MPC/SDKAdapter/sdk-pin.json) · [Hardware qualification](../../../platform/MPC/UI/Compatibility/README.md)

`mpc-host.cpp` uses the pinned SDK host-sim VST lifecycle to load the actual device binary. Build on a Debian 12 cross-compilation host with the `g++-arm-linux-gnueabihf` or `g++-aarch64-linux-gnu` package and the pinned SDK checked out.

```sh
arm-linux-gnueabihf-g++ -std=c++17 -O3 -march=armv7-a -mfpu=neon -mfloat-abi=hard \
  -static-libstdc++ -static-libgcc -Wno-psabi -I "$SDK/tools/host-sim" \
  plugin/EQEngine/benchmarks/mpc-host.cpp -ldl -pthread -o perf01-arm32
aarch64-linux-gnu-g++ -std=c++17 -O3 -static-libstdc++ -static-libgcc \
  -Wno-psabi -I "$SDK/tools/host-sim" plugin/EQEngine/benchmarks/mpc-host.cpp \
  -ldl -pthread -o perf01-arm64
```

On the matching MPC, run under its device lock in a private temporary directory. Put the matching benchmark executable in that directory. Set `PLUGIN` to the verified installed effect or extracted candidate binary.

```sh
touch synthyboyeq-overlay-off
MPCKIT_TMP_DIR="$PWD" SYNTHYBOYEQ_LOG="$PWD/eq.log" \
  ./perf01-arm32 "$PLUGIN" 44100 128 combined 1 3
```

| Workload | Effect configuration |
| --- | --- |
| `baseline` | Default instance |
| `limiter` | 24 enabled bell bands at the default frequency distribution, alternating ±6 dB, True Peak at −6 dB threshold and ceiling, and 16-bit dither |
| `oversampled` | Limiter workload plus Warm and 4× oversampling |
| `fir` | Limiter workload plus linear phase and 2047 taps |
| `spectral` | Limiter workload plus 8192-point spectral dynamics |
| `combined` | Oversampled workload plus both linear phase and spectral dynamics |
| `churn` | Oversampled workload with 30 Hz gain automation and twice-per-second VST chunk recall per instance |
| `spectral-active`, `combined-active` | Corresponding spectral and combined workloads at −52 dB spectral threshold |
| `limiter-automation`, `oversampled-automation`, `fir-automation`, `spectral-automation`, `combined-automation` | Corresponding workloads with H2/H32 changes at approximately 30 Hz and no chunk recall. Spectral cases use −52 dB threshold |
| `spectral-fir-automation`, `spectral-oversampled-automation` | Active spectrum with only one of the two additional stages from `combined-automation`, with the same Gain writes |

The fixture checks the enabled bands, the requested structural values and the exact host-reported total delay before playing. This comparison pins the reserved maximum-limiter latency and the three advanced latency contributions to the measured implementation. The input is deterministic stereo broadband with peaks near +3.5 dBFS. Every test warms up for approximately one second, then records every callback over the requested duration. The benchmark paces callbacks on an ordinary POSIX thread and avoids catch-up bursts after an overrun. Two instances run serially on one callback thread with independent stereo input. The live MPC scheduler can place instances on different audio workers.

Wall time includes preemption and waits. Thread CPU time measures time spent executing on the callback thread. The reported process CPU includes workers and the warm-up. `callback_over` counts callback durations exceeding the audio block interval, and `schedule_over` also includes wake-up lateness. `cpu_over` counts durations that exceed the interval in thread CPU time. The spectral workload reports maximum CPU time on expected FFT hop callbacks and on the intervening callbacks. Peak RSS is the test process high-water mark including workers and startup. The guarded 128 KiB thread uses a sentinel watermark to estimate the maximum touched stack, including thread startup and shutdown. It may undercount untouched gaps and it covers the test thread only. Use the separate MPC application playback probe for driver behavior and redraw.

For a small candidate effect, repeat the matched reference and candidate runs in alternating order and report the run-to-run range alongside p99, the maximum and overrun counts. Pair timing with a deterministic PCM and delay comparison. SynthyBoy's m-1154 through m-1161 used this method. Its pinned-core figures describe isolated scheduling. Final EQ acceptance uses native scheduling with active redraw.

## MPC 3.11.0.12 results

Measured the `bb1c718` 0.2.7 build on Key 61 (ARMv7) and XL (AArch64) with Debian 12 GCC 12 cross-compilers. The MPC application remained running during the separate ABI test. Both devices reported the performance CPU governor. The Key 61 policy reported 1.608 GHz, and the XL policies reported 1.8/2.4/2.4 GHz. Core placement was left to the kernel.

### Live application

The native ALSA stream on both machines reported 44.1 kHz, a 128-sample period and a 384-sample buffer. A repeated C3 triggered the fixture instrument and produced activity on the visible EQ input and output meters.

| Device and trial | Host CPU | Peak sampled host RSS | Process-lifetime host HWM |
| --- | --- | ---: | ---: |
| Key 61, one insert | 79.4–84.3 ticks/s in active samples | 909,856 KiB | 1,022,512 KiB |
| Key 61, two serial inserts and six EQ/Analyzer view switches | 108.7–116.7 ticks/s in active samples | 916,384 KiB | 1,022,512 KiB |
| XL, two serial inserts, editor showing slot 0 | 62.9% median / 67.0% max of one core | 421,644 KiB | 423,724 KiB |
| XL, two serial inserts, editor showing slot 1 | 63.8% median / 69.3% max of one core | 421,644 KiB | 423,724 KiB |

The Key 61 PCM remained `RUNNING` at all 54 samples across the two trials and its trigger timestamp stayed fixed. The temporary second insert was removed without saving. The original curve and project checksums matched after cleanup. On the XL the PCM was `RUNNING` at all 33 samples across the hidden-editor and two visible-editor windows. The GPU helper used 13.5% and 13.9% median CPU in the two visible windows with 12,740 KiB peak RSS. Both views emitted approximately 600 GPU frames per window, and the device journal showed no matching XRUN messages. The saved two-insert XL fixture was left open, with unchanged project checksums.

The development log sampled 434,168 bytes of remaining stack at callback entry on Key 61 and 423,424 bytes on XL, each in a 524,288-byte stack. These are entry probes, so the separate ABI tests estimate the touched depth across the callback. PCM state sampling and journal search did not expose a monotonic XRUN counter. The live trials used the saved workload, while the callback matrix used the stress settings above.

### Installed binary callback measurement

The matrix runs all seven single-instance workloads at 44.1 kHz/128. It also runs the limiter and combined workloads at 48 and 96 kHz with 128/256/512 frames, and the two-instance combined and churn workloads at 44.1 and 48 kHz/128. The alternative rates and blocks are VST test host settings on the device CPU. The observed physical playback configuration is listed above. [Case results](results/mpc-0.2.7-perf01.csv)

At 44.1 kHz/128 the nominal period is 2.90 ms. The rows below compare one instance and 1,035 measured callbacks per run. CPU time is on the callback thread. Deadline overruns use callback wall time.

| Device | Workload | Median CPU | p99 CPU | Max callback wall time | Callbacks over period |
| --- | --- | ---: | ---: | ---: | ---: |
| Key 61 | 24 bands + True Peak | 0.67 ms | 0.80 ms | 3.57 ms | 13 |
| Key 61 | Spectral | 0.70 ms | 9.13 ms | 24.98 ms | 52 |
| Key 61 | Combined | 3.40 ms | 11.79 ms | 19.93 ms | 1,035 |
| XL | 24 bands + True Peak | 0.86 ms | 0.90 ms | 1.00 ms | 0 |
| XL | Spectral | 0.89 ms | 7.97 ms | 8.32 ms | 18 |
| XL | Combined | 1.02 ms | 3.35 ms | 3.49 ms | 37 |

The combined workload exceeds the available CPU period on both targets at 44.1 kHz/128. On Key 61 the median alone exceeds the budget. The isolated spectral runs confirm long execution spikes on the callback thread, consistent with transforms scheduled synchronously at each [spectral hop](../../../modules/SpectralDynamics/include/SpectralDynamics/SpectralDynamics.h). On Key 61 the standalone FIR and oversampling workloads also had callback wall overruns. Its two-instance churn run took up to 16.55 ms for the control operation across both instances between callbacks, which is tracked separately from callback CPU time. The Key 61 limiter-only trial had wall overruns while its highest callback CPU time was 0.86 ms. Tracing is needed to distinguish preemption from blocking in the time spent off CPU.

Each device completed all 23 cases with 19,445 finite-output callbacks. Headless peak RSS reached 33,488 KiB on Key 61 and 34,560 KiB on XL. The maximum touched stack in the guarded benchmark thread was 20,940 bytes on Key 61 and 21,504 bytes on XL.

The release performance gate remains open. The next acceptance run needs a workload that stays within the callback period, native XRUN monitoring, audio-thread blocking checks and long-run allocation measurements.


## FFT and callback optimization

Spectral dynamics runs the forward transform, envelope and gain calculation, inverse transform and overlap-add synchronously at each hop. In a native arm64 8192-point stereo attribution run, the reference forward and inverse transforms took approximately 205 µs together and represented 61–62% of the measured frame work. Packed real transforms reduced that portion to approximately 87 µs in the first optimized build. The frame still completes on its original hop and retains its N-sample spectral delay.

The first package combined the packed real transforms with contiguous convolution history and symmetry folding for linear phase, and polyphase interpolation with retained-phase decimation for oversampling. The XL A/B/A comparison used the installed-generation `bb1c718` reference and a temporary copy of the optimization package in the SDK test host. The audio application remained live and the benchmark used ordinary scheduling with unpinned cores. The hottest displayed sensor reached 66.54 °C. [Per-case A/B/A data](results/mpc-0.2.7-perf01-xl-first-optimization.csv)

| 44.1 kHz, 128 frames | Baseline A | First optimization | Baseline A2 |
| --- | ---: | ---: | ---: |
| Spectral, one instance, p99 callback CPU | 7.92 ms | 4.37 ms | 7.88 ms |
| Spectral, one instance, callback overruns | 14 | 14 | 21 |
| Combined, one instance, callback overruns | 38 | 3 | 27 |
| Combined, two instances, callback overruns | 73 | 3 | 33 |

The first package completed all 23 XL cases with finite output and had 106 wall-time overruns across the full matrix. Baseline A and A2 were focused nine-case runs. The spectral p99 improved against both references, and the isolated spectral case still exceeded the 2.90 ms callback interval. The current source also fuses FFT butterfly stages and reconstructs complementary bins together. In a separate AArch64 Linux VM smoke run, the improved benchmark identified the expected hop work and tracked non-hop outliers separately. The final package needs a repeat on both MPCs. Native playback acceptance still needs coverage of XRUN observations and the stressed fixture.

The final ARM32/ARM64 test archive has SHA-256 `a1219757b6d3166372d5ed90c42cbef8dd9a37706a81649e68dd998afa0fd5ff`. The archive validator reported zero errors and its existing MPC Sample knob warning. The host Release build passed 71 CTests, the standalone check passed 52 configurations, and the pinned SDK simulator qualified at 44.1 kHz/128 and 48 kHz/512. Both independent post-dither meters passed 27 cases each. The SDK state probe found that turning Sidechain Listen off during a live gain edit could leave the detector active in the audio path. The original build reproduced zero output with the host Listen and capture flags off. The adapter now keeps the last accepted monitor slot until the disable command is queued. The targeted sanitizer regression test passed ten consecutive runs after this change, and the complete sanitizer CTest passed all 71 cases.

### Fused FFT and SDK monitor fix on MPC

Both devices completed 23 optimized ABI cases and 19,445 callbacks each with finite output. The reference package bracketed the measurements in two focused nine-case runs. The production MPC application was left running during these tests. [Both A/B/A matrices](results/mpc-0.2.7-perf01-optimized-aba.csv)

| 44.1 kHz, 128 frames | Baseline A | Optimized fixture | Baseline A2 |
| --- | ---: | ---: | ---: |
| XL spectral, p99 callback CPU | 7.93 ms | 3.81 ms | 7.94 ms |
| XL combined, two instances, callbacks over period | 37 | 0 | 77 |
| Key 61 spectral, p99 callback CPU | 8.41 ms | 3.92 ms | 8.39 ms |
| Key 61 combined, one instance, callbacks over period | 1,035 | 60 | 1,035 |

At 44.1 kHz/128 the isolated optimized spectral run used at most 3.90 ms on an expected hop and 0.94 ms between hops on XL. The Key 61 measured 4.45 and 0.92 ms, respectively. In the complete matrices the XL recorded 81 wall-time overruns (63 thread-CPU overruns) and Key 61 recorded 5,714 (4,897 thread-CPU overruns). Expected hop labels use the input sample index. A resumed or rebuilt instance can rebase its transform phase, so these labels are interpreted together with the isolated spectral run. GPU redraw and XRUN sign-off require live playback instrumentation.


### Partitioned convolution and limiter follow-up

The long FIR now uses a direct first block and a partitioned tail, preserving its original coefficients and latency. Spectral dynamics skips the inverse transform for unity-gain frames and uses a separate linear-domain threshold path for manual full-density controls. The limiter precomputes the absolute phase kernels and uses a mirrored absolute sample history. The final limiter independently passed 243 cases per meter with dither off and with 16-bit and 24-bit dither. Both result CSVs matched the previous measurements byte for byte.

Both MPCs finished all 23 matrix cases and three additional −52 dB active-spectral cases. Both sets returned finite output. These final measurements are single runs with ordinary Linux scheduling. [Partitioned FIR and spectral results](results/mpc-0.2.7-perf01-partitioned.csv) · [Results including the optimized limiter](results/mpc-0.2.7-perf01-limiter-optimized.csv)

| 44.1 kHz, 128 frames | Key 61 p99 CPU | XL p99 CPU |
| --- | ---: | ---: |
| 24 bands + True Peak | 0.65 ms | 0.56 ms |
| Linear phase + True Peak | 0.67 ms | 0.56 ms |
| Spectral | 2.56 ms | 2.37 ms |
| Combined, one instance | 2.92 ms | 2.72 ms |
| Spectral active, one instance | 4.41 ms | 3.90 ms |
| Combined active, one instance | 4.73 ms | 4.25 ms |

At 44.1 kHz/128 the active spectrum incurred 43 CPU deadline overruns on Key 61 and 17 on XL. The full 23-case matrix had 265 CPU and 1,882 wall-time overruns on Key 61 and 16 CPU and 20 wall-time overruns on XL. The optimized candidate kept the original reported latency. Its remaining spectral bursts prevent the deadline sign-off. Application-level XRUN instrumentation is pending.

The measured archive SHA-256 is `d51622d2dc07fbea28bdd7e69d31d41ff6d865f64c2c3dd08260f9de3064cca1`. Its 294 non-binary files match the baseline archive byte for byte. Builds use the original skin from `f4a0f85` and only the scoped sources from this optimization.


### CPU spectral hop without extra latency

The candidate prepares compact peak-envelope state, performs windowed FFT packing in bit-reversed order and applies the synthesis window as output becomes due. See the [SpectralDynamics implementation](../../../modules/SpectralDynamics/docs/implementation.md#packed-fft-execution). A host thread-CPU A/B/B/A attribution fixture used stereo 8192-sample frames at −52 dB, with 120 measured active inverse hops per leg. The baseline p99 total frame work was 134–138 µs and the candidate p99 was 99–106 µs. The corresponding whole-hop p99, including sample processing between frame boundaries, was 155–163 µs and 127–137 µs. These are native macOS diagnostics, separate from the paced 128-frame MPC measurements.

The transparent-output check preserved 8192 samples of latency. Nine stereo comparisons against `598dc92` processed 1,064,960 samples each. The largest absolute sample difference was 8.89 × 10⁻¹⁵. The comparisons exercised active and ordinary internal detection, linked and independent channels, sidechain, adaptive modes, boost, and hop-boundary range automation. The independent direct DFT, FFT, envelope and EQ engine host tests also passed.

The paced Key 61 run completed all 50 A/B/A2 and candidate matrix cases, with finite output and exact reported mode latency throughout. At 44.1 kHz/128, the one-instance active spectrum p99 callback CPU time dropped from 4.32–4.37 ms in the two incumbent legs to 3.73 ms in the candidate. The candidate maximum was 3.96 ms CPU and 5.64 ms wall time, with 43 callback overruns. The one-instance active combined workload fell from 4.73–4.74 ms to 4.11 ms p99 CPU. The two-instance active combined candidate used 8.33 ms p99 CPU, within the wide 5.78–9.55 ms spread of the incumbent legs. Across the 26 candidate cases there were 328 thread CPU overruns and 2,448 wall-time overruns against the individual period. This test ran as a separate process and left the MPC project and installation alone. [Per-case measurements](results/mpc-0.2.7-perf01-cpu-hop.csv)

The XL also completed all 50 cases with finite output and exact reported mode latency. The one-instance active spectrum p99 callback CPU time dropped from 3.84–3.93 ms in the incumbent legs to 3.23 ms, with a 3.41 ms CPU maximum, 3.60 ms wall maximum and 24 callback overruns. The one-instance active combined workload dropped from 4.21–4.22 ms to 3.54 ms p99 CPU. In the two-instance active combined workload the candidate had two overruns, with a 4.51 ms maximum wall time. Across all 26 candidate cases there were 63 thread CPU overruns and 63 wall-time overruns against the individual period. Both devices used the candidate archive with SHA-256 `bdd90901a5a003a7b049055abeab8295f78e55ad1bd1fa6fa87ad2c274dd5c19`.

The candidate exceeded the 2.90 ms callback limit on both devices in the separate ABI test. Native audio and redraw XRUN qualification remains open.


### Staged double-precision FFT at the same latency

The next candidate [stages forward groups and inverse columns](../../../modules/SpectralDynamics/docs/implementation.md#packed-fft-execution) around the original spectral hop. It uses the original double-precision radix-four operations, prepared buffers and 8192-sample latency. A native macOS A/B/B/A fixture with 128-sample blocks and zero or 64 samples of alignment offset reduced overall callback p99 from 97.6–101.3 µs to 79.5–82.0 µs for deterministic stereo at an active −52 dB threshold. In the 64-sample checks the aligned second candidate leg improved and the first did not. The 32-sample offset improved in both legs. Work shifted to some intervening callbacks. These runs measure isolated spectral DSP and do not determine the device budget.

The nine active and ordinary output fixtures each compared 1,064,960 samples with the previous CPU hop candidate. They exercised stereo linking, external and internal detection, adaptive modes, boost and automation. Internal FP64 output was bit-identical on macOS and Linux ARM32 (the latter under QEMU). Linux AArch64 GCC differed by at most 5.33 × 10⁻¹⁵ in FP64. All fixtures on both Linux architectures agreed bit for bit at the plugin's FP32 buffer precision. The inverse regression compares every finished column with the unsliced inverse in every output row after editing the spectrum.

On XL, all 64 paced matrix cases and all nine active-draw cases completed with finite output and exact reported mode latency. The isolated one-instance active spectrum p99 callback CPU time fell from 3.22–3.27 ms across the two previous-candidate runs to 2.95 ms, with a 3.15 ms maximum wall time and 32 overruns. With active SynthyBoy PLAY redraw in the existing native process, the same p99 fell from 3.25 ms to 2.95 ms, with a 3.16 ms maximum and 35 overruns. The candidate two-instance active combined workload had a 6.87 ms maximum wall time under redraw. GPU frame counts advanced inside the callback measurement in each redraw case. The archived candidate ZIP SHA-256 is `9c82eba21b83b6c299605c1098375ce3ada9083b50766c736f6ffb2d9fa1a210`. [Per-case measurements](results/mpc-0.2.7-perf01-fft-stages.csv)

Key 61 completed all 64 paced matrix cases and all nine active-draw cases with finite output and exact reported mode latency. The isolated one-instance active spectrum p99 callback CPU time fell from 3.74–3.76 ms to 3.39 ms, with a 5.68 ms maximum wall time and 66 overruns. With active SynthyBoy PLAY redraw the p99 fell from 3.80–3.81 ms to 3.40 ms, with a 7.41 ms maximum and 68 overruns. The candidate two-instance active combined workload had a 17.68 ms maximum wall time under redraw. GPU frame counts advanced throughout each redraw case on Key 61 as well. In the single-instance active candidate cases the observed PLAY draw rate was about 28 frames/s on Key 61 and 55 frames/s on XL.

The redraw test ran the EQ candidate in a separate ABI process alongside the real native GPU workload. Both devices failed the 2.90 ms gate. The production plugin remained installed and the native XRUN qualification is still open.

### Deferred spectral synthesis

This trial calculates spectral gains at the original 8192-sample frame boundary and begins inverse synthesis immediately before the first output sample that needs it. At a 128-sample callback boundary, this moves some work into the next callback. With a 64-sample prefix, both parts can still land in one callback. The spectral delay remains 8192 samples. Nine stereo comparisons against the staged FFT candidate were bit-identical. On each MPC, a paced, single-instance full-plugin ABI fixture produced identical FP32 output across the two packages and measured the same 9106-sample impulse delay reported by the host.

The candidate was measured at 44.1 kHz and 128 samples with the SynthyBoy PLAY GPU frame counter advancing during each timed run. Each row represents 2070 stereo callbacks through the candidate. Times are in milliseconds. [Per-case A/B/A2 measurements](results/mpc-0.2.7-perf01-deferred-synthesis.csv)

| MPC | Prefix (samples) | Workload | CPU p99 | Wall max | Wall overruns |
| --- | ---: | --- | ---: | ---: | ---: |
| XL | 0 | Spectrum, one instance | 2.124 | 2.259 | 0 |
| XL | 64 | Spectrum, one instance | 2.939 | 3.215 | 24 |
| XL | 0 | Combined, two instances | 1.956 | 5.093 | 6 |
| XL | 64 | Combined, two instances | 0.973 | 2.986 | 1 |
| Key 61 | 0 | Spectrum, one instance | 2.453 | 10.250 | 107 |
| Key 61 | 64 | Spectrum, one instance | 3.513 | 9.306 | 92 |
| Key 61 | 0 | Combined, two instances | 3.859 | 17.053 | 1410 |
| Key 61 | 64 | Combined, two instances | 3.899 | 15.205 | 1393 |

Both devices exceeded the 2.90 ms budget. The separate ABI trial did not monitor native audio XRUNs and the candidate was not deployed to the native host. The test archive SHA-256 is `31d3b034630424ab268c52afd2d8f9cfedea7cc8018907f1acbd3a4c5f0b4956`.

A local A/B/B/A recheck of the same host profiles measured the isolated spectral callback at both alignments. At zero prefix the baseline p99 range was 75.25–105.04 µs and the candidate range was 53.92–59.54 µs. At 64 samples the ranges overlapped at 76.79–78.50 µs and 78.33–78.46 µs, respectively. The largest observed baseline and candidate callback at zero prefix was 126.17 µs and 131.71 µs. The recheck did not establish a general worst-case improvement.

### Installed candidate with redraw and Gain automation

The offline-qualified `f113d4a` archive (SHA-256 `6ed3482406d3c22ef17f14982058d71843f8700c98a4331348f11b15808238b1`) was used at 44.1 kHz and 128 samples per period. The timed SDK ABI process loaded the installed ELF, processed a deterministic signal with 24 enabled bands and wrote numbered Gain controls H2 and H32 at approximately 30 Hz. The live MPC independently replayed two native Gain lanes in Read with its own EQ GPU editor drawing. The timed process runs plugin callbacks outside the native MPC scheduler, so these measurements characterize stress under concurrent hardware activity. Each timed case processed 2070 callbacks and recorded 189 pairs of parameter writes.

| MPC | Workload | CPU p99 (ms) | Wall p99 (ms) | Wall max (ms) | Callback overruns |
| --- | --- | ---: | ---: | ---: | ---: |
| Key 61 | Spectral, one instance | 3.575 | 7.348 | 14.892 | 128 |
| Key 61 | Combined, one instance | 4.893 | 12.519 | 40.174 | 918 |
| Key 61 | Combined, two instances | 7.131 | 19.113 | 39.115 | 1979 |
| XL | Spectral, one instance | 2.943 | 2.968 | 3.152 | 37 |
| XL | Combined, one instance | 1.859 | 1.892 | 4.249 | 6 |
| XL | Combined, two instances | 3.378 | 3.391 | 6.618 | 22 |

In the separate 21.032-second Key 61 native interval, the guarded ALSA monitor bound all 21 symbols and counted 7246 playback writes. The PCM trigger epoch stayed constant, and the application and hardware pointers advanced. The EQ GPU helper advanced from frame 7410 to 7923. No new EPIPE, recovery or XRUN state was observed during that interval. One EPIPE was already recorded during startup and fixture setup. Both single-instance stress cases exceeded the callback budget with continuous native playback and Read. The two-instance case also exceeded the budget with continuous EQ GPU drawing and SDK automation. The native playback stimulus did not cover the end of that case.

On XL, the independent 21.014-second native interval completed 7240 direct playback writes with all 21 ALSA bindings, stable running PCM and no EPIPE, recovery or XRUN observations. The same EQ GPU helper advanced from frame 15165 to 15644. All three XL ABI timing workloads exceeded the callback budget with the native Play stimulus and active EQ drawing. The native XRUN intervals on both devices were measured without the separate ABI stress load.

The Key 61 single-instance spectrum peaked at 4.282 ms of thread CPU on an FFT hop. The single-instance combined case peaked at 2.416 ms on a hop and 7.993 ms on an intervening block. A short ARM64 Docker smoke run exercised the new stage-isolation workloads. The combined CPU p99 varied from 0.494 ms to 10.819 ms between adjacent runs, so that VM run could not rank the stages. Repeat the matched cases on device and trace the FIR tail, Character oversampling and limiter separately before choosing a change. The VST used the same slow-block attribution principle for the EMS Ladder and Phaser in measurements m-1131 and m-1132.

On XL, two exploratory four-second cases paired the active spectrum with one additional stage at a time. Both included native Read playback, active EQ drawing and SDK automation. With linear-phase FIR, the maximum callback was 3.824 ms and the maximum non-hop CPU time was 3.756 ms. With Character at 4× instead, the figures were 3.532 ms and 1.114 ms. The two maximum hop CPU times were close at 3.47 ms and 3.42 ms. This single paired trial identifies the partitioned FIR as the first component to trace for non-hop peaks. Repeat the comparison on both models and keep the existing FIR response and latency in any candidate.

### Partitioned FIR bin accumulation trial

The candidate calculates the partitioned tail in four-bin groups. Each bin sums its partitions in the original order, and the real Nyquist bin uses a separate accumulator. It keeps the original 64-sample partition size, filter coefficients and latency. On macOS, the aggregate 2047-tap stereo block CPU p99 across Linear and Natural Phase and six callback offsets fell from 8.959 to 7.126 µs in A/B/B/A trials. The worst observed thread CPU time across those runs fell from 32.5 to 28.3 µs. At the 64-sample offset an individual maximum increased from 18.8 to 28.3 µs.

The paced full-plugin fixtures covered 24 bands, two phase modes, three tap settings and three sample rates. All 18 comparisons on macOS, Linux ARM64 and Linux ARM32 (QEMU) reproduced the reference FP32 PCM and reported and measured impulse delay, including the serial recheck of 96 kHz/2047 Linear Phase on ARM32. The isolated FIR fixtures were FP64 bit-identical on macOS and ARM32. On GCC ARM64 the isolated module grid differed by at most 6.66 × 10⁻¹⁶ in FP64 and 4.66 × 10⁻¹⁰ after conversion to FP32. The A/B candidate archive SHA-256 is `85ce49a109f49e3badf720391f9b998e3717c82360ba308bb8199a5f6bd81004`.

The target comparison loaded the reference and candidate binaries into separate ABI trials at 44.1 kHz/128. With the installed EQ drawing, two live numbered Gain lanes replayed in Read and the harness wrote 189 pairs of Gain values per timed case. All six A/B workload pairs on each model had continuing GPU frame proof and native Play stimulus. The deployed effect remained the reference. The candidate exceeded the 2.90 ms callback budget on both models.

| MPC | Workload | Wall max A → B (ms) | Estimated non-hop CPU max A → B (ms) | Callback overruns A → B |
| --- | --- | ---: | ---: | ---: |
| Key 61 | FIR | 8.776 → 10.317 | 2.143 → 2.305 | 117 → 252 |
| Key 61 | Spectrum + FIR | 19.112 → 16.401 | 5.007 → 7.146 | 413 → 598 |
| Key 61 | Combined, one instance | 19.051 → 22.055 | 5.500 → 7.974 | 918 → 1129 |
| Key 61 | Combined, two instances | 31.251 → 31.786 | 12.051 → 10.733 | 2000 → 2046 |
| XL | FIR | 1.360 → 1.604 | 1.185 → 1.536 | 0 → 0 |
| XL | Spectrum + FIR | 3.816 → 4.041 | 3.731 → 3.938 | 77 → 65 |
| XL | Combined, one instance | 4.478 → 4.216 | 4.375 → 4.177 | 9 → 4 |
| XL | Combined, two instances | 5.987 → 6.333 | 5.919 → 6.304 | 14 → 26 |

The host gain did not generalize to the devices, so the candidate remains experimental. The non-hop column is based on the harness's global sample index. FIR automation can trigger a [prepared replacement](../../PresetManager/include/PresetManager/PresetManager.h) whose [warmup and fade](../../PresetManager/include/PresetManager/LiveEngineSwap.h) run both complete engines. Its spectral hop may fall outside the harness's estimated hop blocks. Trace the actual hop, warmup and fade work per engine before attributing these peaks to FIR alone. This trial did not measure native XRUNs for the candidate.

### FP32 NEON DSP, deferred spectral gain/inverse and FIR-only swap

Candidate commit `c06bb36` (`develop` prior to `W3-1` cleanup; binary archive unchanged for DSP/adapter, `SynthyBoyEQ-0.2.7-mpc-xl-key61-ARM64-ARM32-test.zip`, SHA-256 `b56aa9966262704b6423297339ffd610447f6d12f917dc0279df3b75dcdc2b26`) combines hardware denormal FTZ/DAZ scoping, `SYNTHYBOYEQ_DEV_LOG=OFF`, a FIR-only `PhaseBank` swap eliminating double-engine warmup/fade, FP32 NEON kernels for `RealFFT32`, `PhaseProcessing`, `Oversampling` and `Limiter`, 32-sample `EQEngine` sub-blocks, branchless FP32 `fastTanhf`, and deferred `linearGain` + `beginInverse` on the block-32 callback with an optimized `computeGain()`.

The separate SDK ABI benchmark (`mpc-host.cpp`, `44.1 kHz`, `128` frames, `budget_us = 2902.49 µs`, `1` instance, `1035` blocks, overlay disabled in standalone probe `synthyboyeq-overlay-off`) ran interleaved A/B/A trials against the installed baseline `.so` on **MPC Key 61 (ARM32)** and **MPC XL (ARM64)**:

| Device | Workload | Baseline A / A2 `cpu_p99` (µs) | Candidate B `cpu_p99` (µs) | Candidate B `cpu_max` (µs) | `cpu_over` (A / A2 → B) |
| --- | --- | ---: | ---: | ---: | ---: |
| Key 61 | `limiter` | 615.1 / 628.8 | 551.5 | 604.3 | 0 / 0 → 0 |
| Key 61 | `oversampled` | 1053.5 / 1054.7 | 753.7 | 828.9 | 0 / 0 → 0 |
| Key 61 | `spectral-active` | 3395.0 / 3353.9 | 2193.0 | 2235.3 | 33 / 33 → 0 |
| Key 61 | `combined-active` | 3691.9 / 3704.5 | 2235.0 | 2354.9 | 32 / 32 → 0 |
| Key 61 | `fir-automation` | 1098.4 / 1099.9 | 683.7 | 765.0 | 0 / 0 → 0 |
| Key 61 | `combined-automation` | 4611.0 / 4650.9 | 2320.8 | 2523.5 | 51 / 47 → 0 |
| XL | `limiter` | 541.6 / 540.2 | 493.5 | 501.7 | 0 / 0 → 0 |
| XL | `oversampled` | 930.1 / 928.7 | 700.0 | 714.6 | 0 / 0 → 0 |
| XL | `spectral-active` | 2897.7 / 2871.2 | 1875.1 | 1899.6 | 8 / 2 → 0 |
| XL | `combined-active` | 3241.9 / 3213.9 | 1903.4 | 1937.8 | 19 / 23 → 0 |
| XL | `fir-automation` | 1138.1 / 926.3 | 488.8 | 555.6 | 0 / 0 → 0 |
| XL | `combined-automation` | 3857.3 / 3869.3 | 2046.6 | 2093.0 | 12 / 12 → 0 |

This separate ABI probe recorded `cpu_over = 0` across all 6 single-instance 44.1 kHz/128 workloads on both devices. Native playback XRUNs under active GPU redraw, multi-rate matrices, and 2-instance runs remain to be qualified.

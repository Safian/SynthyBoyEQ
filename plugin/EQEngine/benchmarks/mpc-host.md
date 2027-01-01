# MPC callback workload

[Benchmark policy](../../../docs/engineering/benchmarks.md) · [SDK pin](../../../platform/MPC/SDKAdapter/sdk-pin.json) · Hardware qualification

`mpc-host.cpp` uses the pinned SDK host-sim VST lifecycle to load the actual device binary. Build on a Debian 12 cross-compilation host with the `g++-arm-linux-gnueabihf` or `g++-aarch64-linux-gnu` package and the pinned SDK checked out.

```sh
arm-linux-gnueabihf-g++ -std=c++17 -O3 -march=armv7-a -mfpu=neon -mfloat-abi=hard \
  -static-libstdc++ -static-libgcc -Wno-psabi -I "$SDK/tools/host-sim" \
  plugin/EQEngine/benchmarks/mpc-host.cpp -ldl -pthread -o perf01-arm32
aarch64-linux-gnu-g++ -std=c++17 -O3 -static-libstdc++ -static-libgcc \
  -Wno-psabi -I "$SDK/tools/host-sim" plugin/EQEngine/benchmarks/mpc-host.cpp \
  -ldl -pthread -o perf01-arm64
```

[`tools/bench-mpc.sh`](../../../tools/bench-mpc.sh) does the following steps for a list of workloads and restarts the MPC application afterwards. On the matching MPC, run under its device lock in a private temporary directory. Put the matching benchmark executable in that directory. Set `PLUGIN` to the verified installed effect or extracted candidate binary.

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
| `fir` | Limiter workload plus linear phase and 16383 taps (2047 in the results before 2026-12-27) |
| `spectral` | Limiter workload plus 8192-point spectral dynamics |
| `combined` | Oversampled workload plus both linear phase and spectral dynamics |
| `churn` | Oversampled workload with 30 Hz gain automation and twice-per-second VST chunk recall per instance |
| `spectral-active`, `combined-active` | Corresponding spectral and combined workloads at −52 dB spectral threshold |
| `limiter-automation`, `oversampled-automation`, `fir-automation`, `spectral-automation`, `combined-automation` | Corresponding workloads with H2/H32 changes at approximately 30 Hz and no chunk recall. Spectral cases use −52 dB threshold |
| `limiter-edit` | Limiter workload with threshold changes at approximately 30 Hz |
| `spectral-fir-automation`, `spectral-oversampled-automation` | Active spectrum with only one of the two additional stages from `combined-automation`, with the same Gain writes |

A suffix changes a workload: `@1023`, `@4095`, `@8191` or `@16383` chooses Linear Phase with that many taps and `@natural` Natural Phase, `+matrix` puts the bands on Left and Mid so that the linear stage runs four filters, and `+dynamics` gives every band a dynamic part at the lowest threshold: the gain goes to the full Range and rests there. `+moving` sets the threshold to −20 dB instead, so that the gain of every band moves all the time. `+slope24`, `+slope48` and `+slope96` make every bell that steep, and `+unlinked` sets the Stereo Link of the dynamic bands to 0 %. `+first12` uses 12 bands instead of 24. `+recall` switches twice a second between two saved states that differ in every band, dynamic part, the limiter, the spectral settings, dither and gain scale, and `+switch` does the same by parameter writes; `churn` loads the state it already has. With `SBEQ_TRACE=1` both print the time of every callback with its distance from the last change.

The fixture checks the enabled bands, the requested structural values and the exact host-reported total delay before playing. This comparison pins the latency of the active limiter, the phase mode, the spectral stage and the oversampling to the measured implementation. The input is deterministic stereo broadband with peaks near +3.5 dBFS. Every test warms up for three seconds (one second in the results before 2026-12-31, evening), then records every callback over the requested duration: the settings of a workload replace the engine, and two engines run until the new one takes over. The benchmark paces callbacks on a thread with the priority of the audio threads of the MPC application (`SCHED_RR` 20; the normal one in earlier results, whose wall times include other threads) and avoids catch-up bursts after an overrun. Two instances run serially on one callback thread with independent stereo input. The live MPC scheduler can place instances on different audio workers.

Wall time includes preemption and waits. Thread CPU time measures time spent executing on the callback thread. The reported process CPU includes workers and the warm-up. `audio_cpu_pct` is the share of the callback thread in it, so the difference is mostly the control worker. `rss_early_kib` and `rss_end_kib` are the resident memory after a tenth of the callbacks and at the end. Blocks of 32 to 1024 frames are accepted; the host announces at least 128, as the MPC does. `callback_over` counts callback durations exceeding the audio block interval, and `schedule_over` also includes wake-up lateness. `cpu_over` counts durations that exceed the interval in thread CPU time. The spectral workload reports maximum CPU time on expected FFT hop callbacks and on the intervening callbacks. Peak RSS is the test process high-water mark including workers and startup. The guarded 128 KiB thread uses a sentinel watermark to estimate the maximum touched stack, including thread startup and shutdown. It may undercount untouched gaps and it covers the test thread only. Use the separate MPC application playback probe for driver behavior and redraw.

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

### Key 61 `perf01-arm32` round of 2026-12-28 (`f64005c`)

Measured on Key 61 (MPC OS 3.11.0.12, `acvs` running) against the installed ARM32 binary (`237bf8e4...`) at 44.1 kHz / 128 frames (`budget_us = 2902.49`).

| Workload | Instances / Duration | Median CPU | p99 CPU | Max CPU | `callback_over` / `cpu_over` | `rss_early` → `rss_end` (KiB) |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| `baseline` | 1 / 3 s | 83.42 µs | 112.29 µs | 133.58 µs | 0 / 0 | 15,792 → 15,800 |
| `limiter` (24 bands + TP) | 1 / 3 s | 453.54 µs | 515.08 µs | 577.50 µs | 0 / 0 | 17,864 → 17,872 |
| `oversampled` (4×) | 1 / 3 s | 591.50 µs | 684.25 µs | 748.13 µs | 0 / 0 | 17,856 → 17,864 |
| `fir` (16383 taps) | 1 / 3 s | 444.79 µs | 569.33 µs | 638.75 µs | 0 / 0 | 21,868 → 21,876 |
| `spectral` (8192-pt) | 1 / 3 s | 548.92 µs | 1,497.71 µs | 1,653.17 µs | 0 / 0 | 19,224 → 19,296 |
| `churn` (30 Hz auto + 2/s recall) | 1 / 15 s | 591.50 µs | 769.42 µs | 980.00 µs | 0 / 0 | 17,964 → 18,216 |
| `combined-automation` (all stages) | 1 / 3 s | 641.96 µs | 1,620.79 µs | 1,884.17 µs | 0 / 0 | 24,804 → 25,772 |
| `combined-automation` (all stages) | 2 / 5 s | 1,355.96 µs | 2,631.42 µs | 2,849.58 µs | 394 / 0 | 39,472 → 41,408 |

All runs completed with `finite=1` and exact expected delays. The 8192-point display analyzer in `AnalyzerScene` now also uses a 1024-sample hop (`fftSize >= 8192`), halving its analysis-thread FFT rate.

### Key 61 `perf01-arm32` stereo `DynamicEQ` round of 2026-12-31

Measured on Key 61 (MPC OS 3.11.0.12, `acvs` stopped for the isolated benchmark) at 44.1 kHz / 128 frames (`budget_us = 2902.49`), comparing the `4ee87ba` ARM32 binary (BEFORE) against the stereo-parallelized `Biquad::processStereo` / `SidechainDetector::processStereoDetailed` / `DynamicFilter::processStereo` ARM32 binary (`c3b36aaa...`, AFTER; matching ARM64 binary `5e1ac90f...` installed on XL):

| Workload | Instances / Duration | BEFORE `cpu_p50` / `p99` / `max` (`cpu_over`) | AFTER `cpu_p50` / `p99` / `max` (`cpu_over`) |
| --- | ---: | ---: | ---: |
| `limiter+dynamics` | 1 / 3 s | 1,334.08 / 1,488.96 / 1,547.88 µs (0) | 1,222.67 / 1,394.17 / 1,446.67 µs (0) |
| `limiter+dynamics` | 2 / 3 s | 2,727.67 / 2,923.96 / 2,968.00 µs (35) | 2,444.75 / 2,675.46 / 2,711.04 µs (0) |
| `combined-automation` | 1 / 3 s | 648.96 / 1,595.42 / 1,943.96 µs (0) | 620.08 / 1,575.29 / 1,927.33 µs (0) |
| `combined-automation` | 2 / 5 s | 1,349.25 / 2,572.50 / 2,843.17 µs (0) | 1,327.08 / 2,484.12 / 2,978.50 µs (1) |

Two instances with 24 active dynamic bands each (`limiter+dynamics 2 3`, 48 dynamic bands on one thread) dropped by 282.9 µs median / 257.0 µs max and now fit within the 2,902.49 µs budget with `cpu_over = 0` (`finite=1`, identical `peak=0.476257`).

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


### Key 61 steep slopes and Stereo Link, round of 2026-12-31

ARM32 build of `a9c4778` (`baf54a6f...`), 44.1 kHz / 128 frames (`budget_us = 2902.49`), 3 s per run, one run each, MPC application stopped. Run with [`bench-mpc.sh`](../../../tools/bench-mpc.sh). All bands are bells; thread CPU time in µs. Every output was finite.

| Workload | Instances | p50 | p99 | Max | `cpu_over` of 1035 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `limiter` | 1 | 444 | 520 | 577 | 0 |
| `limiter+slope96` | 1 | 1533 | 1663 | 1764 | 0 |
| `limiter+slope96` | 2 | 3172 | 3389 | 3436 | 1035 |
| `limiter+dynamics` | 1 | 1247 | 1427 | 1460 | 0 |
| `limiter+dynamics` | 2 | 2503 | 2767 | 2814 | 0 |
| `limiter+dynamics+unlinked` | 1 | 1579 | 1783 | 1810 | 0 |
| `limiter+dynamics+unlinked` | 2 | 3220 | 3535 | 3582 | 1035 |
| `limiter+dynamics+slope24` | 1 | 1635 | 1854 | 1887 | 0 |
| `limiter+dynamics+slope48` | 1 | 2474 | 2754 | 2819 | 0 |
| `limiter+dynamics+slope48+unlinked` | 1 | 3403 | 3710 | 3790 | 1035 |
| `limiter+dynamics+slope96` | 1 | 4078 | 4376 | 4480 | 1035 |
| `limiter+dynamics+slope96+unlinked` | 1 | 5788 | 6119 | 6197 | 1035 |
| `limiter+dynamics+slope96+first14` | 1 | 2476 | 2693 | 2748 | 0 |
| `limiter+dynamics+slope96+first16` | 1 | 2820 | 3050 | 3085 | 227 |
| `limiter+dynamics+slope96+unlinked+first9` | 1 | 2265 | 2458 | 2489 | 0 |
| `limiter+dynamics+slope96+unlinked+first11` | 1 | 2797 | 3012 | 3085 | 160 |
| `limiter-automation+dynamics` | 1 | 1248 | 1475 | 1498 | 0 |
| `limiter-automation+dynamics+slope96+first12` | 1 | 2190 | 2614 | 2672 | 0 |
| `limiter-automation+dynamics+slope96` | 1 | 4079 | 4650 | 4679 | 1035 |
| `combined-automation` | 1 | 624 | 1565 | 1903 | 0 |
| `combined-active@16383+matrix+dynamics` | 1 | 1387 | 2612 | 2691 | 0 |
| `combined-active@16383+matrix+dynamics+slope24` | 1 | 1621 | 2678 | 2861 | 0 |
| `churn+dynamics+slope96+first12` (5 s) | 1 | 2281 | 2851 | 4144 | 15 of 1725 |

The workloads of the earlier rounds cost the same as before. 24 dynamic bands fit up to 48 dB/oct with the link at 100 %. At 96 dB/oct 14 of them fit, and 9 with the link at 0 %. The runs leave nothing for the other plug-ins of the project.

### CPU spectral hop without extra latency

The candidate prepares compact peak-envelope state, performs windowed FFT packing in bit-reversed order and applies the synthesis window as output becomes due. See the [SpectralDynamics implementation](../../../modules/SpectralDynamics/docs/implementation.md#real-time-work). A host thread-CPU A/B/B/A attribution fixture used stereo 8192-sample frames at −52 dB, with 120 measured active inverse hops per leg. The baseline p99 total frame work was 134–138 µs and the candidate p99 was 99–106 µs. The corresponding whole-hop p99, including sample processing between frame boundaries, was 155–163 µs and 127–137 µs. These are native macOS diagnostics, separate from the paced 128-frame MPC measurements.

The transparent-output check preserved 8192 samples of latency. Nine stereo comparisons against `598dc92` processed 1,064,960 samples each. The largest absolute sample difference was 8.89 × 10⁻¹⁵. The comparisons exercised active and ordinary internal detection, linked and independent channels, sidechain, adaptive modes, boost, and hop-boundary range automation. The independent direct DFT, FFT, envelope and EQ engine host tests also passed.

The paced Key 61 run completed all 50 A/B/A2 and candidate matrix cases, with finite output and exact reported mode latency throughout. At 44.1 kHz/128, the one-instance active spectrum p99 callback CPU time dropped from 4.32–4.37 ms in the two incumbent legs to 3.73 ms in the candidate. The candidate maximum was 3.96 ms CPU and 5.64 ms wall time, with 43 callback overruns. The one-instance active combined workload fell from 4.73–4.74 ms to 4.11 ms p99 CPU. The two-instance active combined candidate used 8.33 ms p99 CPU, within the wide 5.78–9.55 ms spread of the incumbent legs. Across the 26 candidate cases there were 328 thread CPU overruns and 2,448 wall-time overruns against the individual period. This test ran as a separate process and left the MPC project and installation alone. [Per-case measurements](results/mpc-0.2.7-perf01-cpu-hop.csv)

The XL also completed all 50 cases with finite output and exact reported mode latency. The one-instance active spectrum p99 callback CPU time dropped from 3.84–3.93 ms in the incumbent legs to 3.23 ms, with a 3.41 ms CPU maximum, 3.60 ms wall maximum and 24 callback overruns. The one-instance active combined workload dropped from 4.21–4.22 ms to 3.54 ms p99 CPU. In the two-instance active combined workload the candidate had two overruns, with a 4.51 ms maximum wall time. Across all 26 candidate cases there were 63 thread CPU overruns and 63 wall-time overruns against the individual period. Both devices used the candidate archive with SHA-256 `bdd90901a5a003a7b049055abeab8295f78e55ad1bd1fa6fa87ad2c274dd5c19`.

The candidate exceeded the 2.90 ms callback limit on both devices in the separate ABI test. Native audio and redraw XRUN qualification remains open.


### Staged double-precision FFT at the same latency

The next candidate [stages forward groups and inverse columns](../../../modules/SpectralDynamics/docs/implementation.md#real-time-work) around the original spectral hop. It uses the original double-precision radix-four operations, prepared buffers and 8192-sample latency. A native macOS A/B/B/A fixture with 128-sample blocks and zero or 64 samples of alignment offset reduced overall callback p99 from 97.6–101.3 µs to 79.5–82.0 µs for deterministic stereo at an active −52 dB threshold. In the 64-sample checks the aligned second candidate leg improved and the first did not. The 32-sample offset improved in both legs. Work shifted to some intervening callbacks. These runs measure isolated spectral DSP and do not determine the device budget.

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

The host gain did not generalize to the devices, so the candidate remains experimental. The non-hop column is based on the harness's global sample index. In this round FIR automation could trigger a prepared replacement whose warmup and fade ran both complete engines; that path no longer exists. Its spectral hop could fall outside the harness's estimated hop blocks. Trace the actual hop, warmup and fade work per engine before attributing these peaks to FIR alone. This trial did not measure native XRUNs for the candidate.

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

### Smoothed limiter and halfband oversampling on Key 61

Commit `365c278` (ARM32 `.so` SHA-256 `73b1f81bfd1d7fd6e4a28929377810fc13eadfbdf32d667b573974ae5e84a77f`) against the installed 0.1.0 (`76e0b8fbb09fe84c8b98c4b77ba234b3330624773b4d672c9504ab4ed95eae15`), one interleaved A/B/A round per workload on 2026-12-26: 44.1 kHz, 128 frames, 2902.49 µs budget, one instance, 3 s per run, overlay off, MPC application open and stopped. The 0.1.0 harness was compiled with `-DOVERSAMPLING_DELAY=32`.

| Workload | 0.1.0 A / A2 `cpu_p99` (µs) | `365c278` `cpu_p99` (µs) | 0.1.0 A / A2 `cpu_max` (µs) | `365c278` `cpu_max` (µs) | `cpu_over` (A / A2 → B) |
| --- | ---: | ---: | ---: | ---: | ---: |
| `limiter` | 593.8 / 589.8 | 653.0 | 686.9 / 651.9 | 797.1 | 0 / 0 → 0 |
| `limiter-edit` | 1055.5 / 1065.8 | 643.1 | 1222.1 / 1137.2 | 810.8 | 0 / 0 → 0 |
| `oversampled` | 755.4 / 779.0 | 758.3 | 875.3 / 901.0 | 964.2 | 0 / 0 → 0 |
| `spectral-active` | 2173.2 / 2168.0 | 2235.9 | 2408.3 / 2379.1 | 2342.7 | 0 / 0 → 0 |
| `combined-active` | 2269.2 / 2254.3 | 2304.5 | 2424.9 / 2429.0 | 2547.7 | 0 / 0 → 0 |
| `fir-automation` | 705.8 / 720.1 | 843.2 | 1072.5 / 826.6 | 1029.0 | 0 / 0 → 0 |
| `combined-automation` | 2291.6 / 2344.7 | 2353.2 | 2514.5 / 2481.8 | 2672.8 | 0 / 0 → 0 |

No run exceeded the budget in CPU time and every output was finite. The `limiter` and `fir-automation` p99 rose by about 60 and 130 µs. Threshold changes during playback now cost little more than the resting limiter, because they no longer prepare a second engine. The highest single callback leaves 230 µs of the period. Runs with the spectral stage exceeded the period in wall time in 12 to 21 of 1035 callbacks with both builds, since the MPC application shares the processor.

### Phase modes, dynamic bands and spectral points on Key 61

Measured on 2026-12-27 on MPC OS 3.11.0.12 at 44.1 kHz with 128 frames (period 2902.49 µs): one instance, 3 s per run, overlay off, MPC application open and stopped. All values are thread CPU time in µs. Commit `36f0199` is the first build with the long two-stage filters and Natural Phase as filter sections.

| Workload at `36f0199` | p50 | p99 | Max |
| --- | ---: | ---: | ---: |
| `limiter` | 494 | 574 | 593 |
| `limiter@natural` | 593 | 695 | 755 |
| `limiter@1023` | 360 | 487 | 529 |
| `limiter@4095` | 408 | 525 | 572 |
| `limiter@8191` | 432 | 563 | 599 |
| `limiter@16383` | 462 | 613 | 656 |
| `limiter@16383+matrix` | 571 | 716 | 800 |
| `limiter-automation@natural` | 570 | 765 | 816 |
| `limiter-automation@16383` | 432 | 727 | 810 |
| `limiter-automation@16383+matrix` | 597 | 950 | 1213 |
| `limiter+dynamics` | 1761 | 1967 | 2021 |
| `limiter@natural+dynamics` | 1884 | 2105 | 2137 |
| `limiter@16383+dynamics` | 1705 | 1980 | 2008 |
| `spectral-active` | 605 | 3411 | 3484 |

`spectral-active` exceeded the period in CPU time in 65 callbacks. Peak memory of the test process was 18.7 to 26.2 MB, and the callback thread touched 19.6 KB of its stack.

Commit `a364a58` evaluates the spectral gain law on points and runs the dynamic bands one after the other in sections of 32 samples. Its engine output is bit-identical for the second change.

| Workload | p50 / p99 before | p50 / p99 at `a364a58` |
| --- | ---: | ---: |
| `limiter` | 494 / 574 | 457 / 528 |
| `limiter+dynamics` | 1761 / 1967 | 1352 / 1501 |
| `spectral-active` | 605 / 3411 | 588 / 1562 |
| `spectral-active+dynamics` | max 4923 | 1452 / 2529 |
| `combined-active@16383+matrix+dynamics` | max 4886 | 1432 / 2522 |
| `combined-automation@16383` | not measured | 657 / 1622 |

No callback exceeded the period in CPU time at `a364a58`. In wall time the two heaviest workloads exceeded it in 2 and 8 of about 1035 callbacks, since the MPC application shares the processor. They run every stage at once: 24 dynamic bands, an 8192-point spectral stage, the limiter and, in the second one, the four-filter matrix and oversampling.

### Buffer sizes, two instances and the control worker on Key 61

Measured on 2026-12-27 with the settings of the previous section, 2 to 3 s per run. Every output was finite. The first two tables are commit `5933fe5`, with thread CPU time in µs.

Every stage on (`combined-active@16383+matrix+dynamics`), one instance:

| Frames | Period | p50 | p99 | Max | Over the period |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 32 | 726 | 408 | 1414 | 1585 | 80 of 2758 |
| 64 | 1451 | 784 | 1838 | 1961 | 43 of 1380 |
| 96 | 2177 | 1155 | 2696 | 3005 | 38 of 920 |
| 128 | 2902 | 1546 | 2662 | 2789 | 0 of 690 |
| 192 | 4354 | 2240 | 3907 | 4074 | 0 |
| 256 | 5805 | 3074 | 4229 | 4305 | 0 |
| 512 | 11610 | 6200 | 7542 | 7577 | 0 |

In this round the 8192-point spectral hop did not fit into one callback below 128 frames; [since 2027-01-01](#key-61-spectral-work-across-the-frame-boundary-round-of-2027-01-01) it does. `limiter+dynamics` fits at 32 frames (p99 464, max 500) and at 64 frames (857 / 915).

Two instances one after the other on one thread, 128 frames:

| Workload | p50 | p99 | Max | Over the period |
| --- | ---: | ---: | ---: | ---: |
| `limiter` | 991 | 1124 | 1225 | 0 |
| `limiter@16383` | 1049 | 1257 | 1372 | 0 |
| `limiter@16383+matrix+dynamics` | 2606 | 2900 | 3087 | 6 of 690 |
| `limiter+dynamics` | 2926 | 3228 | 3334 | 401 of 690 |
| `spectral-active` | 1191 | 3422 | 3502 | 43 of 690 |
| `combined-active@16383+matrix+dynamics` | 3262 | 4409 | 4551 | 671 of 690 |

Two instances with 24 bands and the limiter fit. Two with 24 dynamic bands or an 8192-point spectral stage each do not fit on one thread. `churn` for 15 s (a chunk recall twice per second) kept the resident memory at 18.8 MB (+64 KiB).

[`control-worker.cpp`](../../../platform/MPC/SDKAdapter/benchmarks/control-worker.cpp) measures what the control worker does for the display. Before, it sampled all curves again for each movement of a dynamic gain. Now the filter responses are kept and only the bands whose gain moved are redrawn, at the pace of the display.

| Work on Key 61, share of one core | `5933fe5` | Kept responses |
| --- | ---: | ---: |
| Analyzer stream, FFT 2048 / 8192 | 7.3 / 30.2 % | 6.2 / 26.3 % |
| Published frame, FFT 2048 / 8192 | 5.6 / 12.8 % | 2.0 / 4.4 % |
| Curves with 24 moving bands | 53.3 % (17.8 ms each) | 7.6 % (2.5 ms each) |

In the plug-in with `limiter+dynamics`, process CPU without the callback thread fell from 74 to 32 % of a core. The benchmark workloads set the analyzer to 8192 points; its default is 2048. The callback itself is unchanged (p99 1499 µs). Two such instances still exceed the period in CPU time in 208 callbacks.

Native check in the MPC application, one insert at 44.1 kHz with a period of 128 and a buffer of 384 frames: Bass Tamer program (one dynamic band), Linear Phase with 8191 taps, Spectral Dynamics on, chords playing, and a band dragged in the live graph during the sound. Over two runs of 40 and 30 s the PCM stayed `RUNNING` and its trigger time did not change, so there was no XRUN. The busiest audio worker used 48 to 49 % of a core for the whole project and the overlay 11 to 12 %.

### Smoothed limiter and halfband oversampling on XL

Commit `8b3ede7` (ARM64 `.so` SHA-256 `4f805ccb2866f57bd3952c62a6cae0299218ef6934118962bc42f79e11bf8ef5`) against the installed 0.1.0 (`feda8a0687b73397f6873125cda9ce050625e24e282933923bde41609705df49`), measured on 2026-12-26 with the settings and the A/B/A order of the [Key 61 round](#smoothed-limiter-and-halfband-oversampling-on-key-61).

| Workload | 0.1.0 A / A2 `cpu_p99` (µs) | `8b3ede7` `cpu_p99` (µs) | 0.1.0 A / A2 `cpu_max` (µs) | `8b3ede7` `cpu_max` (µs) |
| --- | ---: | ---: | ---: | ---: |
| `limiter` | 492.6 / 502.0 | 530.8 | 510.7 / 520.0 | 556.5 |
| `limiter-edit` | 959.6 / 961.0 | 557.7 | 972.7 / 978.2 | 565.5 |
| `oversampled` | 702.6 / 701.8 | 695.0 | 712.0 / 731.8 | 714.0 |
| `spectral-active` | 1890.3 / 1896.4 | 1937.0 | 1924.4 / 1924.4 | 1960.9 |
| `combined-active` | 1926.5 / 1927.0 | 1900.5 | 1963.5 / 1958.0 | 1951.2 |
| `fir-automation` | 509.5 / 509.8 | 541.3 | 570.2 / 579.0 | 587.1 |
| `combined-automation` | 1958.2 / 2079.0 | 1912.8 | 2119.0 / 2139.1 | 2032.6 |

No callback of either build exceeded the 2902.49 µs period in CPU or wall time, and every output was finite. The `limiter` and `fir-automation` p99 rose by about 30 µs each, and threshold changes during playback cost about 400 µs less. The highest single callback leaves 870 µs of the period. The median CPU time varies between runs of the same build, since the kernel may place the thread on a faster or slower core.

### Key 61 steep dynamic bands in one piece, round of 2026-12-31

ARM32 build of the commit that adds this section (`238749a3...`), otherwise as in the round above. The dynamic stage carries its static band, and all bands run in blocks ([contract](../docs/implementation.md#bands-carried-by-their-dynamic-stage)). 24 bells, thread CPU time in µs, budget 2902.49; "before" is the p99 of the round above. Every output was finite.

| Workload | Instances | p50 | p99 | Max | Blocks over (CPU) | p99 before |
|---|---:|---:|---:|---:|---:|---:|
| `limiter` | 1 | 284 | 361 | 378 | 0 | 520 |
| `limiter+slope96` | 1 | 663 | 766 | 807 | 0 | 1663 |
| `limiter+dynamics` | 1 | 729 | 870 | 926 | 0 | 1427 |
| `limiter+dynamics+unlinked` | 1 | 889 | 1078 | 1117 | 0 | 1783 |
| `limiter+dynamics+slope24` | 1 | 842 | 1024 | 1077 | 0 | 1854 |
| `limiter+dynamics+slope48` | 1 | 1065 | 1297 | 1332 | 0 | 2754 |
| `limiter+dynamics+slope48+unlinked` | 1 | 1313 | 1581 | 1608 | 0 | 3710 |
| `limiter+dynamics+slope96` | 1 | 1517 | 1805 | 1867 | 0 | 4376 |
| `limiter+dynamics+slope96+unlinked` | 1 | 1898 | 2212 | 2269 | 0 | 6119 |
| `limiter-automation+dynamics+slope96` | 1 | 1527 | 1950 | 1985 | 0 | 4650 |
| `limiter-automation+dynamics+slope96+unlinked` | 1 | 1897 | 2374 | 2447 | 0 | 6308 |
| `combined-active@16383+matrix+dynamics+slope24` | 1 | 1414 | 2611 | 2693 | 0 | 2678 |
| `combined-active@16383+matrix+dynamics+slope96` | 1 | 2516 | 3564 | 3688 | 129 of 1035 | |
| `churn+dynamics+slope96` | 1 | 1649 | 2343 | 3131 | 7 of 1725 | |
| `churn+dynamics+slope96+unlinked` | 1 | 2036 | 2921 | 3878 | 18 of 1725 | |
| `limiter+dynamics` | 2 | 1501 | 1778 | 1869 | 0 | 2767 |
| `limiter+dynamics+unlinked` | 2 | 1814 | 2155 | 2214 | 0 | 3535 |
| `limiter+dynamics+slope24` | 2 | 1732 | 2035 | 2057 | 0 | |
| `limiter+slope96` | 2 | 1355 | 1539 | 1626 | 0 | 3389 |
| `limiter+dynamics+slope96` | 2 | 3136 | 3592 | 3688 | 1035 of 1035 | |

Wall time went over the callback in up to 2 of 1035 blocks with one instance and in 25 to 97 with two, where CPU time stayed far below it: other threads of the device interrupted the benchmark, which does not run at the priority of the audio thread.

The same build was then installed on Key 61 and played: a Bell at 164 Hz under a held five-note chord went down by its full Range of −30 dB, and Dynamic was switched off and on twice. The PCM stream kept its trigger time throughout, so there was no XRUN restart, and the application kept running.

### Key 61 moving gain at steep slopes, round of 2026-12-31

ARM32 build of the commit that adds this section (`71e2fc9b...`) against the installed build of the round above (`238749a3...`), both with the present benchmark: `+moving`, three seconds of warm-up, real-time priority. 24 bells, 44.1 kHz / 128 frames, MPC application stopped, thread CPU time in µs, budget 2902.49. Every output was finite.

| Workload | Instances | p50 | p99 | Max | Blocks over (CPU) | p99 before | Max before | Over before |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `limiter+dynamics+slope96` | 1 | 915 | 1056 | 1104 | 0 |  | | |
| `limiter+moving+slope96` | 1 | 1055 | 1241 | 1256 | 0 | 2040 | 2078 | 0 |
| `limiter+moving+unlinked+slope96` | 1 | 1259 | 1499 | 1531 | 0 | 2768 | 2810 | 0 |
| `combined-active@16383+matrix+dynamics+slope96` | 1 | 1517 | 2350 | 2545 | 0 | 3525 | 3787 | 95 of 690 |
| `combined-active@16383+matrix+moving+slope96` | 1 | 1706 | 2599 | 2715 | 0 | 3701 | 3913 | 126 of 690 |
| `churn+dynamics+slope96` | 1 | 1056 | 1781 | 2413 | 0 | 2299 | 3159 | 7 of 1725 |
| `churn+dynamics+unlinked+slope96` | 1 | 1166 | 2095 | 2815 | 0 |  | | |
| `churn+moving+slope96` | 1 | 1174 | 1738 | 2390 | 0 | 2778 | 3683 | 11 of 1725 |
| `churn+moving+unlinked+slope96` | 1 | 1367 | 2027 | 2711 | 0 | 3656 | 4954 | 97 of 1725 |
| `limiter+dynamics+slope96` | 2 | 1899 | 2154 | 2176 | 0 | 3632 | 3716 | 690 of 690 |
| `limiter+moving+slope96` | 2 | 2230 | 2487 | 2537 | 0 | 3910 | 3935 | 690 of 690 |
| `limiter+moving+unlinked+slope96` | 2 | 2688 | 3053 | 3150 | 256 of 1380 |  | | |

The round above held the gain still: at the lowest threshold it reaches the Range and stays there. What it says about dynamic bands holds for that case only; with a moving gain the build of that round needed up to 30 % more in the median.

In wall time as well no block of the cases that fit went over. The last row is from the build just before this one (the FIR change does not touch it): 48 bells at 96 dB/oct with separate Left and Right and a moving gain do not fit on one audio thread.

Two engines run while a replacement warms up. With every stage on (`combined-active@16383+matrix+moving+slope96`) these callbacks took 3.3 to 4.5 ms, in up to 39 blocks in a row. The [round of 2027-01-01](#key-61-preset-changes-with-every-stage-on-round-of-2027-01-01) removes the second engine. The `churn` cases above recall the state that already runs, so they say nothing about a change.

The build was then installed on Key 61 and played: a Bell at 164 Hz under a held chord went down to −29.8 dB of its −30 dB Range, and Dynamic was switched off and on. The PCM stream kept its trigger time, so there was no XRUN restart, and the application kept running.

### Natural Phase in blocks and one engine, round of 2027-01-01

Build of the commit that adds this section (ARM32 `9046e022...`, ARM64 `8ed9b753...`) against the build of the [round below](#key-61-preset-changes-with-every-stage-on-round-of-2027-01-01). Key 61, one instance, 24 bells, 44.1 kHz / 128 frames, 3 s per run (`recall` 6 s, `switch` 8 s), one run each, MPC application stopped, thread CPU time in µs, budget 2902.49. Every output was finite; no block was over in CPU or wall time in the new build.

| Workload | p50 | p99 | Max | p50 before | Max before | Over before |
|---|---:|---:|---:|---:|---:|---:|
| `limiter@natural` | 349 | 435 | 453 | 552 | 677 | 0 |
| `limiter@natural+slope96` | 721 | 832 | 895 | 1812 | 2010 | 0 |
| `limiter@natural+moving+slope96` | 2015 | 2313 | 2337 | 3102 | 3478 | all |
| `limiter@natural+moving+unlinked+slope96` | 2323 | 2709 | 2737 | 3338 | 3468 | all |
| `limiter@natural+matrix+moving+slope96` | 1788 | 2081 | 2104 | 2353 | 2730 | 0 |
| `limiter@natural+moving+slope96+recall` | 1957 | 2316 | 2615 | 3034 | 3159 | all |
| `limiter@natural+moving+slope96+switch` | 1982 | 2439 | 2734 | - | - | - |
| `limiter@natural+moving+unlinked+slope96+recall` | 2306 | 2731 | 2889 | - | - | - |
| `limiter@1023+moving+slope96` | 1614 | 1876 | 1900 | 1602 | 1892 | 0 |
| `limiter+moving+slope96` | 1040 | 1204 | 1225 | - | - | - |
| `combined-active@16383+matrix+moving+slope96+recall` | 1614 | 2437 | 2602 | 1577 | 2634 | 0 |

The static sections of the phase stage ran sample by sample; they now run [band by band in blocks](../../SignalChain/docs/implementation.md#blocks). That alone left the preset changes over, at up to 3.8 ms, because all 24 sections faded at once. They now take turns, four at a time, and the dynamic bands follow after them. The heaviest case, Stereo Link 0 % with a change of preset, peaks 14 µs below the budget of one callback.

The build was installed on Key 61 and played: Natural Phase chosen from the PHASE list and four changes between A and B under a held five-note chord. Graph and meters followed, the PCM stream kept its trigger time, so there was no XRUN restart, and the application kept running.

On the XL (`CPUS=4-7`, the installed file) `limiter@natural+moving+slope96` took 265 / 276 / 284 µs (p50 / p99 / max), with `switch` 263 / 275 / 279, and `combined-active@16383+matrix+moving+slope96+switch` 228 / 506 / 516, no block over. The plug-in was not opened or played there in this round.

### Key 61 preset changes with every stage on, round of 2027-01-01

ARM32 build of the commit that adds this section (`634ebe82...`) against the installed build of the round above (`71e2fc9b...`), both with the present benchmark and two changes per second. 24 bells, 44.1 kHz / 128 frames, MPC application stopped, thread CPU time in µs, budget 2902.49. Every output was finite, and wall time went over in the same blocks as CPU time.

| Workload | Instances | p50 | p99 | Max | Blocks over (CPU) | p99 before | Max before | Over before |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `combined-active@16383+matrix+moving+slope96` | 1 | 1694 | 2482 | 2767 | 0 | 2640 | 2796 | 0 |
| `combined-active@16383+matrix+moving+slope96+recall` | 1 | 1577 | 2415 | 2634 | 0 of 3450 | 3831 | 4696 | 182 of 1725 |
| `combined-active@16383+matrix+moving+slope96+switch` | 1 | 1602 | 2428 | 2652 | 0 of 3450 | 4102 | 4733 | 482 of 1725 |
| `oversampled+moving+slope96+recall` | 1 | 1168 | 1534 | 1815 | 0 | 2382 | 2692 | 0 |
| `limiter@natural+moving+slope96+recall` | 1 | 3034 | 3079 | 3159 | 1380 of 1380 | 3085 | 3149 | 1380 of 1380 |
| `limiter+moving+slope96+recall` | 2 | 2111 | 2703 | 3454 | 3 of 1725 | 3418 | 3835 | 54 of 1380 |
| `limiter+moving+slope96+switch` | 2 | 2125 | 2700 | 2910 | 1 of 1725 | 3596 | 3789 | 54 of 1380 |

A run of the last build but one, whose code differs by a declaration only, gave 0 of 6900 blocks over for each of the two `combined-active` changes.

Two causes. A second engine ran with the first one until it had warmed up; now the running engine takes the whole preset and changes four bands at a time, away from the spectral frames. After that 7 to 19 blocks per four seconds were still over, none of them in a change: the control thread designed the next filter with transforms of 65536 points and pushed the audio thread out of the shared 1 MiB cache, which made the callbacks of the spectral frames up to 40 % longer. The [split transform](../../../modules/PhaseProcessing/docs/implementation.md#design) removed that.

With two instances the benchmark changes both presets in the same callback. The blocks that are still over are those in which both engines start their transaction, about 120 µs each besides four fades and the second limiter, or in which both reset after a chunk, about 450 µs each. Natural Phase with 24 moving bells at 96 dB/oct did not fit in this round, with or without a preset change; see the round above.

The build was then installed on Key 61 and played: side A with a Low Cut at 21.6 kHz, side B with the band off, and five changes between them under a held chord. Graph and meters followed. The PCM stream kept its trigger time, so there was no XRUN restart, and the application kept running. The PRESET list of the MPC did not open on an injected tap, so a preset from that list was not tried on the device.

### Key 61 two instances at steep slopes in longer blocks, round of 2027-01-01

ARM32 build `330be958...`, 44.1 kHz / 128 frames, MPC application stopped, 24 bells per instance, thread CPU time in µs, budget 2902.49. No block was over in CPU or wall time and every output was finite. The figures before are those of the last rounds of the same case.

| Workload | Instances | Seconds | p50 | p99 | Max | p99 / max before |
|---|---:|---:|---:|---:|---:|---:|
| `limiter+moving+unlinked+slope96` | 2 | 30 | 2319 | 2538 | 2596 | 3053 / 3150 |
| `limiter+moving+slope96+recall` | 2 | 30 | 1815 | 2210 | 2817 | 2703 / 3454 |
| `limiter+moving+slope96+recall`, second run | 2 | 30 | 1815 | 2208 | 2833 | |
| `limiter+moving+slope96+switch` | 2 | 30 | 1860 | 2310 | 2714 | 2700 / 2910 |
| `limiter+moving+slope96` | 2 | 10 | 1910 | 2066 | 2110 | |
| `limiter+dynamics` | 2 | 10 | 971 | 1099 | 1165 | |
| `limiter+moving+unlinked+slope96+recall` | 1 | 10 | 1105 | 1393 | 1679 | |
| `limiter@natural+moving+unlinked+slope96+recall` | 1 | 10 | 2177 | 2537 | 2790 | |
| `combined-active@16383+matrix+moving+slope96+recall` | 1 | 10 | 1462 | 2287 | 2404 | |

Three changes of the [dynamic filter](../../../modules/DynamicEQ/docs/implementation.md#block-processing) did it. The middle value of a section has a shorter chain of dependent operations (41 instead of 52 cycles per sample of four sections), the operations of four sections alternate over four samples at a time (35 cycles), and a band runs over the whole callback instead of 32 samples. With 64 samples the first case took 2625 (p99), with 128 it took 2519. The two instances still change their preset in the same callback; the slowest blocks of these runs are single ones at different distances from the change, with 70 to 85 µs left.

A single precision form with four sections in a register and Kahan sums kept the errors below -130 dB, but the whole dynamic stage ran 23 % slower with it on this core than with the double precision form, so it was dropped.

The build was then installed on Key 61 and played: a Bell at 164 Hz with 30 dB of moving gain under a held chord, switched off and on. The PCM stream kept its trigger time, so there was no XRUN restart, and the application kept running.

### Key 61 spectral work across the frame boundary, round of 2027-01-01

Base `2c5c573` against the build that spreads the work of an 8192-point frame across 256 samples ([method](../../../modules/SpectralDynamics/docs/implementation.md#real-time-work)), plug-in `8208b3da...`. 44.1 kHz, 24 bands, MPC application stopped, 5 s per run, thread CPU time in µs. `combined-automation` runs every stage with the 16383-tap linear phase and 4x oversampling. Every output was finite and every delay the expected one.

| Workload | Frames | Instances | Budget | p50 | p99 | Max | Over | p99 / max / over before |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `combined-automation` | 128 | 2 | 2902 | 1294 | 2554 | 2743 | 0 | 3038 / 3271 / 106 |
| `spectral-automation` | 128 | 2 | 2902 | 790 | 2294 | 2490 | 0 | 2738 / 2949 / 3 |
| `combined-automation` | 128 | 1 | 2902 | 618 | 1262 | 1457 | 0 | 1472 / 1647 / 0 |
| `combined-automation` | 64 | 1 | 1451 | 314 | 825 | 888 | 0 | 1195 / 1292 / 0 |
| `combined-automation` | 32 | 1 | 726 | 172 | 454 | 535 | 0 | 1059 / 1221 / 108 |
| `spectral-active` | 32 | 1 | 726 | 99 | 396 | 469 | 0 | 1031 / 1147 / 108 |

### XL steep dynamic bands in one piece, round of 2026-12-31

ARM64 build of `2f5b584` (`8c40aa49...`) against its parent `d98bf95` (`c631e94d...`), 44.1 kHz / 128 frames, 3 s per run (`churn` 5 s), one run each, MPC application stopped, `CPUS=4-7` in [`bench-mpc.sh`](../../../tools/bench-mpc.sh). The XL has four Cortex-A55 (cores 0-3) and four Cortex-A76 (cores 4-7), and the MPC application runs its audio threads on the A76. Without `CPUS` the scheduler puts a run on either kind and the figures do not compare. 24 bells, thread CPU time in µs, budget 2902.49. Every output was finite; no block was over in CPU or wall time in the new build.

| Workload | Instances | p50 | p99 | Max | p99 before |
|---|---:|---:|---:|---:|---:|
| `limiter` | 1 | 94 | 102 | 108 | 119 |
| `limiter+slope96` | 1 | 251 | 262 | 268 | 380 |
| `limiter+dynamics` | 1 | 241 | 252 | 256 | 366 |
| `limiter+dynamics+unlinked` | 1 | 277 | 291 | 299 | 451 |
| `limiter+dynamics+slope96` | 1 | 470 | 483 | 491 | 1175 |
| `limiter+dynamics+slope96+unlinked` | 1 | 553 | 567 | 573 | 1597 |
| `limiter-automation+dynamics+slope96+unlinked` | 1 | 554 | 609 | 615 | 1673 |
| `combined-active@16383+matrix+dynamics+slope96` | 1 | 811 | 1129 | 1145 | 1189 |
| `churn+dynamics+slope96+unlinked` | 1 | 609 | 851 | 1028 | 2326 |
| `limiter+dynamics` | 2 | 467 | 486 | 493 | 715 |
| `limiter+dynamics+slope96` | 2 | 926 | 951 | 958 | 2322 |
| `limiter+dynamics+slope96+unlinked` | 2 | 1091 | 1117 | 1127 | 3130, all blocks over |

The build was then installed on the XL and played: a Bell at 179 Hz with Dynamic on under a held five-note chord, switched off and on twice. The PCM stream kept its trigger time, so there was no XRUN restart, and the application kept running.

# SpectralDynamics — benchmarks

Host only (Apple Silicon Mac, -O3, linked stereo pair on white noise, 128-sample callbacks at 44.1 kHz, per callback the fastest of 7 repeats, largest of 4000 callbacks). Runs differ by about 20% at the small sizes. The table is from the version that evaluated the gain law on every bin.

| N | 50% overlap with per-bin detector (previous) | overlap 4, band detector | overlap 2, band detector |
| ---: | ---: | ---: | ---: |
| 512 | 5–6 µs | 7–11 µs | 6–8 µs |
| 2048 | 16–24 µs | 18–26 µs | 18–22 µs |
| 8192 | 75–89 µs | 67–85 µs | 70–87 µs |

On MPC Key 61 the whole effect with an active 8192-point stage took at most 1562 µs of thread CPU in 99% of the 128-sample callbacks once the gain law ran on points. On every bin it took 3411 µs, which is more than the period of 2902 µs. Since the work of a frame is spread across 256 samples, two instances fit into 128 samples and one into 32 ([round of 2027-01-01](../../../plugin/EQEngine/benchmarks/mpc-host.md#key-61-spectral-work-across-the-frame-boundary-round-of-2027-01-01)). [Callback matrix](../../../plugin/EQEngine/benchmarks/mpc-host.md#phase-modes-dynamic-bands-and-spectral-points-on-key-61)

Compare candidates with identical input, compiler flags and accuracy targets. Record target hardware, clock, warmup, sample rate, block size, channels, parameter update rate, median/p99/max block time, cycles/sample, memory, latency and error as applicable. Keep raw results in module-local benchmarks/results when available. Host/UI benchmarks must not substitute for audio-thread measurements.

# Oversampling — native FIR measurements

## Halfband production stages

Darwin arm64, Apple M5 Pro, Apple Clang 21.0.0, `-O3`. The response row is the level of a sine through interpolation and decimation relative to 1 kHz at 44.1 kHz. The alias row is the 11 kHz cubic fixture described below, at 48 kHz over a coherent window.

| Quantity | Previous windowed FIR | 2× | 4× |
| --- | ---: | ---: | ---: |
| 18 kHz (dB) | −1.3 | within 0.007 | within 0.007 |
| 19 kHz (dB) | −5.2 | within 0.007 | within 0.007 |
| 20 kHz (dB) | −13.8 | within 0.007 | within 0.007 |
| Folded third harmonic relative to 1× (dB) | not measured with this window | −73.7 | −74.3 |
| Delay (samples) | 32 | 47 | 53 |

In one timing run of the same probe a sample cost 13.9 ns at 2× and 19.7 ns at 4×, against 19.2 and 33.9 ns for the previous filter. On Key 61 the [complete callback](../../../plugin/EQEngine/benchmarks/mpc-host.md#smoothed-limiter-and-halfband-oversampling-on-key-61) at 4× costs the same as with the previous filter within the spread of the runs. The same holds [on XL](../../../plugin/EQEngine/benchmarks/mpc-host.md#smoothed-limiter-and-halfband-oversampling-on-xl).

The sections below describe the previous windowed FIR, which they call production, and the prototype that led to the current stages. Check out `37f1096` to reproduce them.

## Previous windowed FIR

Darwin arm64, Apple M5 Pro, Apple Clang 21.0.0, CMake Release. A mono 11 kHz, 0.9-peak sine at 48 kHz is passed through a cubic transfer at each factor. The existing complex projection measures the folded third harmonic at 15 kHz. Timing excludes configuration and input setup and includes a volatile result store per sample. Each batch processes 1024 samples, with 128 batches recorded after 16 warmups. The p99 uses nearest rank.

| Factor | Alias relative to 1× (dB) | Median ns/sample | p99 ns/sample | Highest ns/sample |
| ---: | ---: | ---: | ---: | ---: |
| 1× | 0 | 0.61 | 0.61 | 0.69 |
| 2× | −53.74 | 162.09 | 176.31 | 181.19 |
| 4× | −53.75 | 662.50 | 702.31 | 708.13 |

From this module directory:

```sh
cmake -S . -B /tmp/Oversampling-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/Oversampling-build --target test_Oversampling
/tmp/Oversampling-build/test_Oversampling --measure
```

These measurements establish a native baseline for the existing FIR on one stimulus.

## Polyphase interpolation and retained decimation

Re-ran the cubic probe in A/B/A order on the same Darwin arm64 host with Apple Clang 21.0.0. A was the original direct FIR at `f4a0f85`. B was the polyphase implementation with phase-zero decimation. Folded-aliased levels agreed at the reported precision in every run.

| Factor | Direct A1 median ns/sample | Polyphase B median ns/sample | Direct A2 median ns/sample | Polyphase B p99 ns/sample |
| ---: | ---: | ---: | ---: | ---: |
| 1× | 0.49 | 0.49 | 0.49 | 0.53 |
| 2× | 144.27 | 33.53 | 144.69 | 36.38 |
| 4× | 663.00 | 69.58 | 663.31 | 73.53 |

## Matched-fidelity halfband comparison

The [offline probe](../benchmarks/halfband.py) compares the production windowed FIR convolution with one (2×) or two (4×) Blackman-windowed halfband stages on each side of the cubic transfer. It tries 17 to 129 taps in steps of eight at 48 kHz, with coherent 0.9-peak tones at 3, 7, 9, 11, 13, 15 and 17 kHz. The comparison window is 2400 samples after 480 samples of settling. A candidate matches this fixture when both linear and cubic fundamental changes stay within 0.1 dB of production and no folded third harmonic exceeds production by more than 1 dB. The criteria are local to the comparison grid.

| Factor | Shortest matching halfband length per stage | Max linear delta | Max cubic delta | Worst folded alias delta |
| ---: | ---: | ---: | ---: | ---: |
| 2× | 113 | 0.0026 dB | 0.0053 dB | −4.7253 dB |
| 4× | 113 | 0.0027 dB | 0.0053 dB | −4.7931 dB |

The 113-tap prototype has 57 nonzero coefficients per stage. Folded-harmonic cancellation varies with tap length, and the 121- and 129-tap candidates did not match this grid.

From the project root, run `python3 modules/Oversampling/benchmarks/halfband.py` with NumPy 1.26.4 and SciPy 1.13.1 or compatible versions. The runner prints every measured row.

## Sparse streaming halfband on the host

The [streaming prototype](../benchmarks/halfband-stream.cpp) groups the odd taps into symmetric pairs and uses only the center tap on the even phase. Each decimator retains the phase-zero sample. The 4× path cascades two 2× stages. The C++ streaming outputs for production and the prototype agreed with the independent SciPy upsample/filter/downsample reference to within 2.00 × 10⁻¹⁵ at 2× and 1.67 × 10⁻¹⁵ at 4× across all samples of the linear and cubic tone grid. The streamed response matches the 113-tap rows above.

The linear impulse peak equaled each kernel's declared delay. Timing used 1024-sample batches of the 11 kHz cubic fixture on a Darwin M5 Pro with Apple Clang 21.0.0 and `-O3`. Each leg used 16 warmup batches and 128 measured batches. The table gives the range across three A/B/B/A runs with ordinary host scheduling. Timings are per input sample and exclude setup.

| Factor | Kernel | Delay (samples) | Median (ns) | p99 (ns) | Maximum (ns) |
| ---: | --- | ---: | ---: | ---: | ---: |
| 2× | Production | 32 | 33.18–35.64 | 35.12–38.41 | 35.28–43.42 |
| 2× | Halfband | 56 | 16.80–16.89 | 17.62–25.27 | 18.31–32.80 |
| 4× | Production | 32 | 68.97–69.38 | 72.96–80.81 | 80.32–86.55 |
| 4× | Halfband | 84 | 37.92–38.90 | 40.93–46.96 | 41.71–48.83 |

The prototype adds 24 samples at 2× and 52 at 4×. It remains a benchmark candidate. MPC callback cost and the acceptability of the additional latency are open.

```sh
mkdir -p build-local/halfband-host
c++ -O3 -std=c++17 -I modules/Oversampling/include \
  modules/Oversampling/benchmarks/halfband-stream.cpp -o build-local/halfband-host/halfband-stream
build-local/halfband-host/halfband-stream --render > build-local/halfband-host/render.csv
python3 modules/Oversampling/benchmarks/halfband.py --streaming-render build-local/halfband-host/render.csv
build-local/halfband-host/halfband-stream --measure
```

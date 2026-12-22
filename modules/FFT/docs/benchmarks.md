# FFT native measurements

2026-12-20, production code from a8ae74e, Darwin 27.3.0 arm64 T6050, Apple clang 21, CMake Release (-O3 -DNDEBUG). One channel, no parameter updates, nominal 48 kHz. Each operation is a forward plus inverse complex transform. Setup excluded. Plan arrays hold N/2 complex doubles and N indices. The caller supplies N complex doubles. No windowing or buffered sample delay.

| Length | Median ns | p99 ns | Highest ns |
|---|---:|---:|---:|
| 512 | 4000.0 | 4750 | 13125 |
| 2048 | 19083.0 | 20041 | 20167 |
| 8192 | 89187.5 | 103292 | 124000 |

[Raw samples](../benchmarks/results/fft-host.csv) list length then 128 steady-clock times in nanoseconds after 16 warmups. Nearest-rank p99. No cycle count, WCET guarantee or MPC performance claim. Run from this module.

```sh
cmake -S . -B /tmp/FFT-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/FFT-build --target test_FFT
/tmp/FFT-build/test_FFT --measure
```

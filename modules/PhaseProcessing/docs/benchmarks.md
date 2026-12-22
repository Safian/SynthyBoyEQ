# PhaseProcessing native measurements

2026-12-20, production code from a8ae74e, Darwin 27.3.0 arm64 T6050, Apple clang 21, CMake Release (-O3 -DNDEBUG). One channel, no parameter updates, nominal 48 kHz. Each operation is 128 samples through one direct linear FIR, shared convolver implementation for both designs. Setup excluded. Coefficients and history total two doubles per tap per channel. Fixed linear delay is (taps−1)/2 samples, causal delay is zero.

| Length | Median ns | p99 ns | Highest ns |
|---|---:|---:|---:|
| 255 | 20083.5 | 25333 | 29958 |
| 511 | 45041.0 | 49084 | 57500 |
| 1023 | 96000.0 | 112958 | 116041 |
| 2047 | 196417.0 | 215750 | 233917 |

[Raw samples](../benchmarks/results/phase-host.csv) list length then 128 steady-clock times in nanoseconds after 16 warmups. Nearest-rank p99. No cycle count, WCET guarantee or MPC performance claim. Run from this module.

```sh
cmake -S . -B /tmp/PhaseProcessing-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/PhaseProcessing-build --target test_PhaseProcessing
/tmp/PhaseProcessing-build/test_PhaseProcessing --measure
```

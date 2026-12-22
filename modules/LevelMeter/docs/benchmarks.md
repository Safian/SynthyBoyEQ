# LevelMeter — host block-kernel timing

Darwin arm64, Apple M5 Pro, Apple Clang 21.0.0, CMake Release. The fixture precomputes a finite sinusoid and calls `measureLevel` once for each mono block. Each timed batch performs 512 calls. The table shows nanoseconds per block from 128 batch averages after 16 warmup batches, with nearest-rank p99. Input setup is excluded and timing includes the caller loop and volatile result store.

| Block samples | Median ns | p99 ns | Highest ns |
| ---: | ---: | ---: | ---: |
| 32 | 15.8 | 17.8 | 18.1 |
| 128 | 103.4 | 110.5 | 111.2 |
| 512 | 452.3 | 531.3 | 537.0 |
| 1024 | 787.2 | 872.2 | 875.9 |

From this module directory:

```sh
cmake -S . -B /tmp/LevelMeter-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/LevelMeter-build --target test_LevelMeter
/tmp/LevelMeter-build/test_LevelMeter --measure
```

This timing covers the standalone stateless kernel. Meter publication cadence, hold and falloff still require measurements on both MPC targets.

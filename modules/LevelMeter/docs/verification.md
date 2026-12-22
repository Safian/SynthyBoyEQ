# LevelMeter verification

The [test](../tests/test.cpp) checks silence, full-scale clipping, an invalid sample, null input, empty blocks and a 1 kHz half-scale cosine over 100 complete periods. At 44.1, 48 and 96 kHz, partitions of 1, 31, 128 and 1024 samples preserve peak 0.5 and duration-weighted RMS 0.5/√2 to within 1e-8, including short final blocks. Apple Clang 21 C++17 -O3 on arm64 macOS passed. This stateless block primitive does not implement hold or display ballistics.

Run independently with `cmake -S . -B /tmp/LevelMeter-build && cmake --build /tmp/LevelMeter-build && ctest --test-dir /tmp/LevelMeter-build --output-on-failure`.

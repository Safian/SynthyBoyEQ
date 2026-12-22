# Stereo output cost

Run the standalone CMake Release target `test_OutputProcessing --measure`. Apple Clang 21, macOS arm64, steady clock, 48 kHz stereo, 128-sample blocks, unity input/output, 1 ms sample-peak limiter at −6 dB, 24-bit dither, 100 warmup blocks and 1,001 measured blocks gave 4,292 / 4,459 / 5,083 ns median / p99 / maximum per block. The independent direct matrix is the static reference. The production decomposition keeps independently smoothed controls and latency-aligned dry history. Host cost does not establish an MPC deadline.

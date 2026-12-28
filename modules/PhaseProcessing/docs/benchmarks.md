# PhaseProcessing native measurements

2026-12-27, Darwin 27.3.0 arm64, Apple clang, -O3, one thread of a loaded Mac. 128-sample stereo blocks of the [convolver](implementation.md#convolution), 16000 per case. A block of 512 samples holds four of them, which do different shares of the tail job, so the table gives the mean and the worst of the four median times. Single highest times are scheduling noise of the host and are not listed.

| Taps | Left/Right mean, worst µs | Matrix mean, worst µs |
|---|---|---|
| 1023 | 4.1, 4.1 | 6.4, 6.4 |
| 2047 | 6.1, 7.6 | 8.2, 9.5 |
| 4095 | 6.2, 7.3 | 8.9, 9.5 |
| 8191 | 7.0, 7.4 | 11.0, 11.3 |
| 16383 | 8.8, 9.4 | 13.2, 13.6 |

The previous convolver (64 direct taps and equal blocks of 64) took 5.2 to 6.0 µs for 2047 taps in Left/Right. While a filter is exchanged at 16383 taps the Left/Right blocks take 10.6 µs on average and 11.7 µs at worst.

Design on the control thread for 24 bands: linear phase about 3 ms with one stereo basis and 13 ms for the matrix, at any length; Natural Phase about 2 to 3 ms. A response of 512 points takes about 1 to 2 ms. Heap held by a stereo [SignalChain](../../../plugin/SignalChain/README.md) with 24 stereo bands: 209 KiB at 1023 taps, 481 KiB at 4095, 769 KiB at 8191, 1313 KiB at 16383 (matrix 1713 KiB) and 150 KiB in Natural Phase. During an edit one more bank exists: 412 KiB at 16383 taps (matrix 812 KiB). The matrix design needs about 5.5 MiB while it runs.

No cycle count, WCET guarantee or MPC performance claim. Run from the repository root.

```sh
c++ -std=c++17 -O3 -Imodules/FFT/include -Imodules/PhaseProcessing/include modules/PhaseProcessing/benchmarks/convolution.cpp -o /tmp/convolution && /tmp/convolution
```

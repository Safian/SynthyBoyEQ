# ParameterSmoother verification

The [standalone test](../tests/test.cpp) checks exact endpoints for ramps of 1–4096 samples, a new target during a move, an immediate change, invalid targets, and a modulated one-pole reference across 256 sixteen-sample updates. See the [alternative comparison](research.md) and [host benchmark](benchmarks.md).

## Rapid automation of the whole plug-in on Key 61 (2027-01-01)

A lane writes a new value in every block of 128 samples at 44.1 kHz while a low tone plays. The table gives the strongest component beside the tone, above 2 kHz for levels and above 8 kHz for the frequency, over Zero Latency, Zero Latency with dynamics, Natural Phase and Linear Phase with 4095 taps. Key 61, ARM32, `synthyboyeq-arm32.so` `284dc8e4…`, MPC application stopped.

| Lane | Fade shape, best and worst mode | Without smoothing |
| --- | --- | --- |
| Gain, 1.5 dB steps | −127 to −92 dB | −22 dB |
| Gain, between 12 and −12 dB | −112 to −87 dB | −7 dB |
| Frequency, 250 Hz to 4 kHz | −129 to −118 dB | |
| Output Gain, 1.5 dB steps | −101 to −91 dB | −22 dB |
| Output Gain, between 12 and −12 dB | −91 dB | −7 dB |

With the straight line of before, the same lanes left −60 to −48 dB in Output Gain, −52 dB in the gain of Linear Phase and −48 dB with dynamics. The test `MPCTimelineHost` fails above −75 dB. It runs on the computer with the other host tests and on an MPC with [`bench-mpc.sh … test:timeline`](../../../tools/bench-mpc.sh).

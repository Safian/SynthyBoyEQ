# ParameterSmoother verification

The [standalone test](../tests/test.cpp) checks exact endpoints for ramps of 1–4096 samples, an interrupted ramp, an immediate change, invalid targets, and a modulated one-pole reference across 256 sixteen-sample updates. See the [alternative comparison](research.md) and [host benchmark](benchmarks.md). Rapid modulation of the complete MPC EQ remains a separate release check.

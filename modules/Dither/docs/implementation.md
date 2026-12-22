# Dither — baseline implementation

Deterministic seeded PRNG; use distinct seeds per channel. Off is exact passthrough. Intended only for explicit final quantization, not enabled by default in floating-point host. The algorithm uses no noise shaping. The [distribution checks](verification.md) cover bounded sequences.

[Public API / source](../include/Dither/Dither.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

## 0.2.1 integration contract

The shared bit-depth validator is exposed to the event path; supported changes are discrete. See [engine contract](../../../plugin/EQEngine/docs/implementation.md).

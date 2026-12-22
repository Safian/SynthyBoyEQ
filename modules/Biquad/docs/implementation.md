# Biquad — baseline implementation

Double precision TDF-II; configure rejects invalid coefficients and resets state. Nonfinite audio/intermediate values reset and return zero; tiny states are flushed. No allocation in process. Control thread must not mutate live audio state. Coefficient updates while streaming are not supported.

[Public API / source](../include/Biquad/Biquad.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

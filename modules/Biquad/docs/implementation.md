# Biquad — baseline implementation

Double precision TDF-II; configure rejects invalid coefficients and resets state. Nonfinite audio/intermediate values reset and return zero; tiny states are flushed. No allocation in process. Control thread must not mutate live audio state. While streaming, the audio owner may set the next coefficients with `glide()`, which keeps the state; the caller passes valid sets only. Each blended set is stable by itself. That does not prove the behaviour under fast modulation, so the caller limits when a glide is used (see [ParametricEQ](../../ParametricEQ/docs/implementation.md)).

[Public API / source](../include/Biquad/Biquad.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

`process` also takes a block of one channel or of two with the same coefficients. The kernel is written once over [one or two lanes](../include/Biquad/Lanes.h): NEON double precision on ARM64, two interleaved scalars elsewhere. `Magnitude` in the same header looks for non-finite values and tiny states in the histories once after the block, with integer comparisons of the bits and one transfer from the vector unit; a non-finite block is silent.

[StateVariable.h](../include/Biquad/StateVariable.h) has the state variable form of a biquad and the exchange of its integrator states with the direct form states.

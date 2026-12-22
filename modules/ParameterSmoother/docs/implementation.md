# ParameterSmoother — baseline implementation

Sample-count ramp, finite inputs, no allocation. Caller owns thread and parameter mapping; this is not yet integrated with live filter modulation.

[Public API / source](../include/ParameterSmoother/ParameterSmoother.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

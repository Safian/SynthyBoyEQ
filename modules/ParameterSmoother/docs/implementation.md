# ParameterSmoother — baseline implementation

`ParameterSmoother` moves a value in a given number of samples; finite inputs, no allocation, the caller owns thread and parameter mapping. `fadeShape` is the same curve for crossfades and coefficient moves: [ParametricEQ](../../ParametricEQ/README.md), [DynamicEQ](../../DynamicEQ/README.md), [PhaseProcessing](../../PhaseProcessing/README.md), [Limiter](../../Limiter/README.md), [OutputProcessing](../../OutputProcessing/README.md), [EQEngine](../../../plugin/EQEngine/README.md).

[Public API / source](../include/ParameterSmoother/ParameterSmoother.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

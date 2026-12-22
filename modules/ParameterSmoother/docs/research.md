# ParameterSmoother research

The comparison uses a one-pole filter driven by identical input and the analytical coefficient ramp from the previous value to the new target over sixteen samples. The production smoother matches its output within 1e-13 in the [test](../tests/test.cpp). A first-order exponential with a sixteen-sample time constant remains more than 0.1 from each alternating target at the end of the interval. Use the fixed ramp when the modulation update interval requires an exact endpoint.

[Measured native cost](benchmarks.md) · [References](references.md)

# ParameterSmoother — references

Starting reading (not a completed literature review): [technical reference](https://www.dsprelated.com/freebooks/filters/).

[FabFilter Pro-Q documentation](https://www.fabfilter.com/help/pro-q/) is a feature/workflow reference only; it does not establish proprietary algorithms. Record exact chapter, authors, version, date, relevance and license before implementation. For non-DSP modules prioritize host SDK documentation and state/UI contracts.

The fade shape is the interpolant of [Ken Perlin, Improving Noise, SIGGRAPH 2002](https://mrl.cs.nyu.edu/~perlin/paper445.pdf), chosen there for the same reason: no step in the second derivative.

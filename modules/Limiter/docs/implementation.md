# Host implementation

[Public API](../include/Limiter/Limiter.h) · [Canonical controls](../parameters.json) · [Mathematics](mathematics.md) · [Tests](../tests/test.cpp).

`LookaheadLimiter` implements sample peak and an eight-phase intersample reconstruction model. `SamplePeakLimiter` is a source-compatible alias. All allocations and latency changes occur during stopped construction. A segment tree gives bounded logarithmic sliding-maximum updates. Both modes use threshold-to-ceiling drive, independently linked target gains, immediate downward correction, exponential release and a final numerical clamp.

Sample Peak uses the direct sample envelope. True Peak uses the absolute contribution bound with extra delay equal to the 32-sample filter support. The longer filter adds 16 samples to the prior True Peak latency. The True Peak target reserves headroom for the finite phase grid and for downstream dither and float rounding. `TruePeakInterpolator` also exposes its modeled peak for tests. The [independent final output checks](verification.md#independent-post-dither-true-peak-check) measure beyond this internal reconstruction model.

The audio callback computes the bound with precomputed absolute phase coefficients and a mirrored absolute-sample history. Four independent partial sums shorten the dependency chain. A small upward rounding allowance covers the reduction of each fractional phase. The signed history supports the diagnostic peak readout with the same phase geometry.

The True Peak bound applies to continuous wet output at a fixed ceiling. A reset discards history, and bypass can exceed the ceiling. Lookahead lets the limiter reduce gain before a peak arrives.

## 0.2.1 integration contract

`PreparedControls` validates numeric drive, ceiling, release and link against the prepared enabled/mode/latency topology. Compatible controls can update without reallocation. Existing delayed samples and history remain, so abrupt changes to the ceiling may be audible. See [engine contract](../../../plugin/EQEngine/docs/implementation.md).

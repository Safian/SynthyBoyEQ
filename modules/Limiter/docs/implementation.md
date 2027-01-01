# Host implementation

[Public API](../include/Limiter/Limiter.h) · [Canonical controls](../parameters.json) · [Mathematics](mathematics.md) · [Tests](../tests/test.cpp).

`LookaheadLimiter` implements sample peak and an eight-phase intersample reconstruction model. `SamplePeakLimiter` is a source-compatible alias. All allocations and latency changes occur during stopped construction. A segment tree gives bounded logarithmic sliding-maximum updates. Both modes use threshold-to-ceiling drive, independently linked target gains, a sliding hold, exponential release, gain smoothing over the lookahead and a final numerical clamp.

`GainSmoother` runs after the hold and release. Three cascaded running averages span lookahead+1 samples in total, so the gain starts to fall when a peak enters the window and reaches its target when the peak leaves the delay. Each running sum is replaced by a freshly accumulated one at every wrap, which removes rounding drift. With zero lookahead there is nothing to smooth over and the gain follows its target at once. The order of the stages and the box lengths follow the published designs listed in [research](research.md).

Sample Peak uses the direct sample envelope. True Peak uses the largest interpolated magnitude with extra delay equal to the 32-sample filter support. It spreads an attack over at least eight samples. At shorter lookaheads these come out of that delay. The True Peak target reserves headroom for the finite phase grid, for longer meter filters and for downstream dither and float rounding. The [independent final output checks](verification.md#independent-post-dither-true-peak-check) measure beyond this internal reconstruction model.

The audio callback runs `pushFast` with single-precision phase coefficients and a mirrored sample history. Four independent partial sums shorten the dependency chain. Inputs that overflow single precision use the double path. `push` is the double-precision reference for tests.

The True Peak ceiling applies to continuous wet output at a fixed ceiling. A reset discards history, and bypass can exceed the ceiling. Lookahead lets the limiter reduce gain before a peak arrives.

## 0.2.1 integration contract

`latencyFor` returns the delay of a configuration without building a limiter (empty for a refused configuration).

`PreparedControls` validates numeric drive, ceiling, release and link against the prepared enabled/mode/latency topology. Compatible controls can update without reallocation. Existing delayed samples and history remain. Threshold drive and ceiling move with [ParameterSmoother](../../ParameterSmoother/README.md) over a length the caller passes; [EQEngine](../../../plugin/EQEngine/README.md) uses its 5 ms transition. The ceiling travels with the delayed sample, so each output sample is held to the ceiling its gain was computed for. See [engine contract](../../../plugin/EQEngine/docs/implementation.md).

# CharacterProcessing — baseline implementation

Three stopped-selectable character modes. Clean bypasses the oversampler and preserves finite input; Subtle/Warm apply distinct symmetric soft clipping via the [Oversampling](../../Oversampling/README.md) public API.

[Public API](../include/CharacterProcessing/CharacterProcessing.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

No proprietary emulation, no even-harmonic warmth model, no automatic make-up gain. A change of the oversampling ratio, or between Clean and a character that is oversampled, changes the latency and is stopped-only.

No optimality or hardware claim.

The stopped selection is now composed by [SignalChain](../../../plugin/SignalChain/README.md), which owns stereo integration and combined bypass latency.

## 0.2.1 integration contract

`setModeSameLatency` switches a prepared character mode only when the effective latency is unchanged, with the oversampling configuration retained. The drive moves there over 1024 samples; the oversampler keeps running. See [engine contract](../../../plugin/EQEngine/docs/implementation.md).

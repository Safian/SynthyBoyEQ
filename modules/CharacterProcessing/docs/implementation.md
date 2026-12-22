# CharacterProcessing — baseline implementation

Three stopped-selectable character modes. Clean bypasses the oversampler and preserves finite input; Subtle/Warm apply distinct symmetric soft clipping via the [Oversampling](../../Oversampling/README.md) public API.

[Public API](../include/CharacterProcessing/CharacterProcessing.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

No proprietary emulation, no even-harmonic warmth model, no matched-loudness or THD+N characterization. Mode/ratio switching changes latency and is stopped-only.

No optimality or hardware claim.

The stopped selection is now composed by [SignalChain](../../../plugin/SignalChain/README.md), which owns stereo integration and combined bypass latency.

## 0.2.1 integration contract

`setModeSameLatency` switches a prepared character mode only when the effective latency is unchanged, with the oversampling configuration retained. It is a discrete change, not a smoothed drive ramp. See [engine contract](../../../plugin/EQEngine/docs/implementation.md).

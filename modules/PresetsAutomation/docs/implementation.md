# PresetsAutomation — baseline implementation

Static band snapshot codec, bounded generic `SnapshotHistory<State>` for control-thread undo/redo and two A/B slots. The static band wrapper validates through [ParametricEQ](../../ParametricEQ/README.md), uses a fixed sample rate and rejects uninitialized A/B recall. The generic history reserves storage at construction and requires nothrow copy/move value states. Its owner is responsible for validation before commit. [PresetManager](../../../plugin/PresetManager/README.md) reuses the same history for complete stopped snapshots.

[Public API](../include/PresetsAutomation/PresetsAutomation.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

Full stopped plugin-state serialization is owned by [PluginState](../../../plugin/PluginState/README.md); this DSP-independent module remains the static band codec and shared history owner. PresetManager owns file I/O. Host automation and MIDI learn are outside the codec. Do not call history or codec from audio thread. Keep stored enum ordinals stable across supported schemas.

No optimality or hardware claim.

The band value schema introduced `SBEQ-BANDS 2`, preserving real cut slope and Brickwall state. Version 1 accepts only its original discrete order domain; version 2 permits a validated magnitude-only configuration. The value codec does not imply a runnable IIR bank: [PluginState](../../../plugin/PluginState/README.md) validates the selected processing path before engine staging. Full plugin migration is owned there.

## Persistent band identity (band schema 3, plugin schema 7)

`BandConfig::id` (0 = unassigned) is the persistent band identity. It is unique within a state, kept through edits, moves between slots, undo/redo and recall of the same state, and never reused: `assignBandIds` only grows its counter. A new band (add, duplicate, split, match) starts at 0 and receives the next id. The band codec `SBEQ-BANDS 3` stores the id per band (1 and 2 stay readable, ids 0). The DSP never reads the id.

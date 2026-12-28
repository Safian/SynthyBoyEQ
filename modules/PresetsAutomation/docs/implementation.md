# PresetsAutomation — baseline implementation

Static band snapshot codec, bounded generic `SnapshotHistory<State>` for control-thread undo/redo and two A/B slots. The static band wrapper validates through [ParametricEQ](../../ParametricEQ/README.md), uses a fixed sample rate and rejects uninitialized A/B recall. The generic history reserves storage at construction and requires nothrow copy/move value states. Its owner is responsible for validation before commit. [PresetManager](../../../plugin/PresetManager/README.md) reuses the same history for complete stopped snapshots.

[Public API](../include/PresetsAutomation/PresetsAutomation.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

Full stopped plugin-state serialization is owned by [PluginState](../../../plugin/PluginState/README.md); this DSP-independent module remains the static band codec and shared history owner. PresetManager owns file I/O. Host automation and MIDI learn are outside the codec. Do not call history or codec from audio thread. A changed enum ordinal or field needs a new version number.

No optimality or hardware claim.

`SBEQ-BANDS 4` is the only version read and written. It keeps the real cut slope, Brickwall and the band id. The value codec does not imply a runnable IIR bank: [PluginState](../../../plugin/PluginState/README.md) validates the selected processing path before engine staging.

## Persistent band identity

`BandConfig::id` (0 = unassigned) is the persistent band identity. It is unique within a state, kept through edits, moves between slots, undo/redo and recall of the same state, and never reused: `assignBandIds` only grows its counter. A new band (add, duplicate, split, match) starts at 0 and receives the next id. The codec stores the id per band. The DSP never reads the id.

`SnapshotHistory::follow` moves the current state on without a step and keeps the redo entries; `insertStep` adds the step later. `SnapshotHistory::adopt` copies the undo, redo and A/B entries of another history; `dropUndo` and `dropRedo` remove an entry the owner cannot apply.

# Interaction — baseline implementation

Host-neutral static band editor uses [PresetsAutomation](../../PresetsAutomation/README.md) BandState and [ParametricEQ](../../ParametricEQ/README.md) validation. Add/delete/duplicate, multi-select and atomic multi-edit; log graph mapping and equal-temperament snap.

[Public API](../include/Interaction/Interaction.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Canonical selection model

[`BandSelection`](../include/Interaction/Selection.h) is the single owner of the selected set, the focused (primary) band, frequency-ordered navigation and slot generations. `BandEditor` embeds it; the MPC graph (`GraphSelection`) and the Q-Link focus (`SelectedBand::bind`) share one instance instead of keeping their own copies.

- A slot whose occupancy changes gets a new generation and leaves the selection (`reconcile`). A `SlotRef` taken before an erase or reuse no longer resolves. Wholesale replacement (preset recall, sketch replacement) calls `invalidateAll`.
- `step(±1)` selects the next/previous occupied band by frequency (ties by slot), wrapping.
- Numeric entry: `parseNumeric` is a locale-free text parser (`1.2k`, `1,2 kHz`, `-3.5 dB`, no exponent); `BandEditor::enter`/`setValue` apply it to the focused band on a candidate copy and commit only if the whole bank validates.
- The selection is control-thread UI state, not DSP state. Dynamic-band companions (the dynamic frequency) stay with the caller, as in `GraphSelection::adjust`.

## Remaining limitations

Numeric entry is committed as one `PresetManager` transaction by `EQActions::enter` (value or text on the focused band; a dynamic band keeps following its static frequency). `Sketch::apply` with a `GraphSelection`, and `GraphTouch::invalidate`, drop selection and slot references.

No sketch reconstruction or solo in this module (they live in the SDKAdapter over the same bank). The host owns `selected_band`. Queued edits use the bank generation and persistent band identity as described below. No UI gesture acceptance on hardware. Editor is control-thread owned, not a second DSP state source.

No optimality or hardware claim.

## Persistent band identity and moves

`BandSelection` follows a band by `BandConfig::id`: when a band moves to another slot (`BandEditor::move`, a swap when the target is occupied) selection and focus move with it, and a `BandRef{id}` taken before the move still resolves (`slotOf`). A band that is gone leaves the selection; ids are never reused, so a `BandRef` cannot resolve to a different band. `SlotRef{slot,generation}` stays for slot-bound references. Bands without an id (0) are tracked by slot occupancy as before.

Host binding stays slot-based: automation lanes and Q-Link maps follow the slot, not the band (Open MPC SDK-PORTING.md / NOTES.md). After a move the band values are written to the new slot; the lanes stay on their slots.

### Live MPC path carries the persistent band id

`DisplayTelemetry::BandCurve::id` and `GraphEdit::band` carry `BandConfig::id` from the display snapshot through the touch (`LiveGraphTouch`, Q scroll) to the control worker. Before staging, the worker resolves the id against the accepted bank (`resolveGraphEdit` in `GraphHostEdit.h`): the edit follows the band to the slot it holds now, and a band that is gone drops the edit. Add and bands without an id keep the slot and the queue generation. Checked by `test_MPCGraphInteraction`, the host build, the aarch64 cross-build with overlay and `test_MpcKitAnalyzer` (Linux container); not run on a device.

### Slot move in the live graph menu

The long-press menu has a fourth option, "Next slot" (`GraphAction::MoveSlot`, a choice of this project; no source describes a touch gesture for it): the band, with its static and dynamic host values, goes to the next slot (wrapping) or swaps with the band there. `stageGraphEdit` swaps the host values, `carryMovedIds` exchanges the persistent ids, the worker publishes every changed slot and selects the destination. Host automation and Q-Link maps stay on the slots. Checked in `test_MPCGraphInteraction` (staging, wrap, ids), the aarch64 cross-build and the Linux `test_MpcKitAnalyzer` (menu scene); not run on a device.

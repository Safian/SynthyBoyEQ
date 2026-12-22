# Interaction — verification

## Targeted baseline checks

Add and duplicate into stable free slots, multi-select and atomic multi-edit; invalid edit preserves old state; erase; graph forward/inverse mapping error below 1e-12; piano snap; capacity exhaustion leaves state intact.

[Executable test](../tests/test.cpp) · [Executed host evidence](../../../docs/engineering/host-validation.md).

## Production acceptance

See [remaining tasks](../../../TODO.md), [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

## Selection and numeric entry (host)

Frequency-ordered navigation with wrap and focus-less start; slot references invalidated by erase, reuse and wholesale replacement; text parsing accepted and rejected forms; numeric entry rejected by filter validation leaves the bank intact. Graph selection and Q-Link focus share one model in the SDKAdapter [graph test](../../../platform/MPC/SDKAdapter/tests/test_graph.cpp). Host only; no MPC claim.

Persistent identity (this round): ids are assigned on add, the same id survives `move`/swap with selection, primary and `BandRef`, an erased id stays unresolved and is not handed out again, duplicate gets a fresh id, invalid moves are rejected. Codec: `SBEQ-BANDS 3`/schema 7 round trip, legacy ids assigned in slot order, duplicate ids rejected, `PresetManager` ids stable through undo/redo and never reused.

Standalone Release qualification passed on the [measured host](benchmarks.md). The reference uses standard pair sorting across 19 occupied slots with ties and holes. Two complete forward cycles and one reverse cycle agree exactly. Additional checks exercise 200 exact decimal conversions and malformed entries, including an overflowing decimal divisor. Both replacement APIs reject invalid near-maximum IDs without exhausting future identifiers. An occupied-slot swap invalidates the old slot reference. Hardware input handling is outside this module.

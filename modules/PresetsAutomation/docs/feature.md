# PresetsAutomation — functional specification

Status: see [manifest](../module.json). UI location: EQ.

## Purpose and behavior
Factory/user/default presets, undo/redo, A/B, MIDI learn, automation and project recall.

## Contract
Controls listed above are intended, not released. Define units, valid ranges, defaults, reset, invalid-input behavior, automation and bypass where applicable before coding. Internal modules expose an API rather than a user control. Host-dependent functions require capability validation; unavailable controls must be disabled and documented.

## Acceptance focus
Test roundtrip, migration, sample offsets and deterministic recall.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

## Implemented subset

See [implementation](implementation.md) for the current host API and limitations.

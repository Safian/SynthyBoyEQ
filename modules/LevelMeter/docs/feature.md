# LevelMeter — functional specification

Status: see [manifest](../module.json). UI location: Internal.

## Purpose and behavior
Peak/RMS and clipping detection with display ballistics.

## Contract
Controls listed above are intended, not released. Define units, valid ranges, defaults, reset, invalid-input behavior, automation and bypass where applicable before coding. Internal modules expose an API rather than a user control. Host-dependent functions require capability validation; unavailable controls must be disabled and documented.

## Acceptance focus
Verify known tones, silence, hold and block-size independence.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

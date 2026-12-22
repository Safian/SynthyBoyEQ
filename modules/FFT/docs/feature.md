# FFT — functional specification

Status: see [manifest](../module.json). UI location: Internal.

## Purpose and behavior
Reusable transform with declared size, layout, normalization and plan lifetime.

## Contract
Controls listed above are intended, not released. Define units, valid ranges, defaults, reset, invalid-input behavior, automation and bypass where applicable before coding. Internal modules expose an API rather than a user control. Host-dependent functions require capability validation; unavailable controls must be disabled and documented.

## Acceptance focus
Compare portable and target-optimized FFT; roundtrip and allocation tests.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

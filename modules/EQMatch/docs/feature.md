# EQMatch — functional specification

Status: see [manifest](../module.json). UI location: Analyzer.

## Purpose and behavior
Capture input and reference; derive editable bands and choose band count.

## Contract
Controls listed above are intended, not released. Define units, valid ranges, defaults, reset, invalid-input behavior, automation and bypass where applicable before coding. Internal modules expose an API rather than a user control. Host-dependent functions require capability validation; unavailable controls must be disabled and documented.

## Acceptance focus
Compare greedy fitting and constrained optimization; test synthetic targets.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

## Implemented subset

See [implementation](implementation.md) for the current host API and limitations.

# EnvelopeFollower — functional specification

Status: see [manifest](../module.json). UI location: Internal.

## Purpose and behavior
Track peak or RMS level with attack/release.

## Contract
[Detector configuration](parameters.md) defines timing and reconfiguration. A nonfinite input resets the detector and returns zero. The internal follower has no bypass control.

## Acceptance focus
Compare time constant definitions; step response and silence tests.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

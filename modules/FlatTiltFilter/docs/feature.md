# FlatTiltFilter — functional specification

Static section design implemented. UI location: EQ.

## Purpose and behavior
Apply a constant tilt in dB per octave. From 20 Hz to 20 kHz the response keeps to the line within the [tested tolerance](verification.md).

## Contract

See [implementation](implementation.md) and [parameters](parameters.md).

## Acceptance focus
Fit SOS or FIR to log-frequency target; measure error.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

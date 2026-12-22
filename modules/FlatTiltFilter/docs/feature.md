# FlatTiltFilter — functional specification

Static section design implemented. UI location: EQ.

## Purpose and behavior
Apply approximately constant dB/octave tilt. The verified response-accuracy claim is limited to 100 Hz–4 kHz at a 1 kHz pivot on the documented sample-rate and slope grid. See [the measured tolerance](verification.md). The response and pivot controls support a wider range. Near the design-band edges, response error can be substantially larger.

## Contract

See [implementation](implementation.md) and [parameters](parameters.md).

## Acceptance focus
Fit SOS or FIR to log-frequency target; measure error.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

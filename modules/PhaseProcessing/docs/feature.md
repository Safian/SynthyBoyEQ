# PhaseProcessing — functional specification

Status: see [manifest](../module.json). UI location: Output.

## Purpose and behavior
Select Zero Latency, natural phase or linear phase with quality options. Natural phase is composed by [SignalChain](../../../plugin/SignalChain/README.md) from the IIR bank and a short correction FIR designed here.

## Contract
Controls listed above are intended, not released. Define units, valid ranges, defaults, reset, invalid-input behavior, automation and bypass where applicable before coding. Internal modules expose an API rather than a user control. Host-dependent functions require capability validation; unavailable controls must be disabled and documented.

## Acceptance focus
Compare SOS, corrected IIR and partitioned convolution; test phase and reported latency.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

## Implemented subset

See [implementation](implementation.md) for the current host API and limitations.

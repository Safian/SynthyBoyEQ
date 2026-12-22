# FractionalSlope — functional specification

Status: see [manifest](../module.json). UI location: EQ.

## Purpose and behavior

Choose a nominal cutoff steepness or Brickwall for Low Cut/High Cut. Integer-order choices use the existing Butterworth baseline. A continuous choice between supported nominal slopes defines a magnitude target without quantization. Brickwall defines a step target, not a literal discontinuous realized response. For the current supported processing modes and limitations see [implementation](implementation.md); the phase-dependent realization is owned by [SignalChain](../../../plugin/SignalChain/README.md).

[Parameter contract](parameters.md) · [Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

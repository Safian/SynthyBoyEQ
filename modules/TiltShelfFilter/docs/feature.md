# TiltShelfFilter — functional specification

Status: see [manifest](../module.json). UI location: EQ.

## Public contract

Signed tilt is the gain difference between Nyquist and DC. Two opposing shelves pivot at unity.

[Section design](implementation.md) uses sample rate and frequency in Hz, both finite and positive, with frequency strictly below Nyquist. Second-order Q is a finite positive ratio. Gain is finite in dB. Invalid inputs and unstable results return an empty optional. The module owns no host parameters, defaults, automation or bypass. The caller configures the returned coefficients in Biquad, which clears its state on successful configuration.

[Mathematics](mathematics.md) · [Verification](verification.md) · [Cost](benchmarks.md)

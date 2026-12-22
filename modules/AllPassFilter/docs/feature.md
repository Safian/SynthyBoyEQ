# AllPassFilter — functional specification

Status: see [manifest](../module.json). UI location: EQ.

## Public contract

The numerator reverses the denominator. This changes phase without equalizing magnitude.

[Section design](implementation.md) uses sample rate and frequency in Hz, both finite and positive, with frequency strictly below Nyquist. Second-order Q is a finite positive ratio. Invalid inputs and unstable results return an empty optional. The module owns no host parameters, defaults, automation or bypass. The caller configures the returned coefficients in Biquad, which clears its state on successful configuration.

[Mathematics](mathematics.md) · [Verification](verification.md) · [Cost](benchmarks.md)

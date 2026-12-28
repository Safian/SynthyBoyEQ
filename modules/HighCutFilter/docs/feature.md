# HighCutFilter — functional specification

Status: see [manifest](../module.json). UI location: EQ.

## Public contract

Low-pass sections follow the analog slope and have no zero at Nyquist. An odd-order cascade starts with a first-order stage. Slope selection and FIR design belong to callers.

[Section design](implementation.md) uses sample rate and frequency in Hz, both finite and positive, with frequency strictly below Nyquist. Second-order Q is a finite positive ratio. Invalid inputs and unstable results return an empty optional. The module owns no host parameters, defaults, automation or bypass. The caller configures the returned coefficients in Biquad, which clears its state on successful configuration.

[Mathematics](mathematics.md) · [Verification](verification.md) · [Cost](benchmarks.md)

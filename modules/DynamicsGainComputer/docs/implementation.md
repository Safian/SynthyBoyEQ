# DynamicsGainComputer — baseline implementation

Two activation laws, above-threshold compression and below-threshold expansion. `signedDynamicGainDb` maps their capped magnitude onto the sign of the EQ range; this is a signed EQ correction, not a complete set of broadband compressor/expander operating modes. The caller supplies the effective threshold, including any automatic adjustments. Finite input contract, no allocation. The audio path of [DynamicEQ](../../DynamicEQ/README.md) uses the same law without branches in single precision (`GainLaw`), tested against this one.

[Public API / source](../include/DynamicsGainComputer/DynamicsGainComputer.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

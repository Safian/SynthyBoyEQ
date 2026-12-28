# PhaseCorrelation — baseline implementation

`phaseCorrelation` is the calculation of one block. Undefined returns nullopt, not false mono safety. `CorrelationMeter` is the display value of a running signal: the three energies are averaged with a time constant of 0.3 s and divided afterwards, so bass reads steadily. It also gives the side share for the Mid/Side bars. One second after the signal has ended the reading is cleared.

[Public API / source](../include/PhaseCorrelation/PhaseCorrelation.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

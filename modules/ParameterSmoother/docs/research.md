# ParameterSmoother research

| Method | End of the move | Left behind |
| --- | --- | --- |
| straight line | exact | a corner at both ends and at every new target |
| one pole | never exact | a corner at every new target |
| [fade shape](mathematics.md), new target waits | exact | no corner |

The module used the straight line until 2027-01-01. Measured in the whole plug-in, a lane with a new Output Gain in every block left −48 to −60 dB above 2 kHz beside a 100 Hz tone; with the fade shape −85 to −100 dB. [Figures](verification.md).

[Measured native cost](benchmarks.md) · [References](references.md)

# Baseline implementation

[Public design API](../include/FlatTiltFilter/FlatTiltFilter.h) uses the [fractional power primitive](../../FractionalSlope/README.md) and its finite-band SOS approximation. [Canonical parameters](../parameters.json) define a dedicated tilt slope (not peaking gain), design interval and defaults. 0 dB at the pivot within the accuracy of the fit; pivot must lie within the design interval. Zero tilt is identity. No promise of exact slope at DC or near Nyquist, and no commercial algorithm equivalence claim. [Tests](../tests/test.cpp) and [verification](verification.md).

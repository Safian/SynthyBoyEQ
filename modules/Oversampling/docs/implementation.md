# Oversampling — baseline implementation

Stopped configuration selects 1x, 2x or 4x. One halfband FIR stage per octave on each side surrounds a caller-provided nonlinear operation. Ratio 1 is direct. Mono instances can be composed for stereo. Processing uses fixed arrays; invalid input is replaced by zero.

The outer stage has 95 taps (Kaiser window, β 6.76). The second stage of the 4x path has 23 taps (β 8.5), because its transition band is wide. Every second tap of a halfband filter is zero apart from the centre, so each stage computes one dot product of 48 or 12 taps and one plain delay per pair of samples. Mirrored fixed-size histories keep the dot products contiguous across wraparound. The 4x path delays the inner signal by one doubled-rate sample, which makes its total delay a whole number of input samples. Coefficients and histories are single precision.

The delay is 47 samples at 2x and 53 samples at 4x. The previous windowed FIR had 32 samples and attenuated the top octave.

[Public API](../include/Oversampling/Oversampling.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

Target benchmarks remain open. The passband ends at 20 kHz for a 44.1 kHz input (`Oversampling::passband`) and scales with the input rate. Attenuation above it is intentional. Change the ratio while processing is stopped.

No optimality or hardware claim.

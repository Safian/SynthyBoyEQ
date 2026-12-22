# HighCutFilter — baseline mathematics

RBJ bilinear-transform baseline: omega=2*pi*f/Fs, c=cos(omega), alpha=sin(omega)/(2Q). second-order low-pass; zero at Nyquist. See the coefficient equations in [W3C Audio EQ Cookbook](https://www.w3.org/TR/audio-eq-cookbook/); normalization and pole conditions are owned by [Biquad](../../Biquad/README.md).

The first-order variant is the bilinear transform of the analog single-pole cut, prewarped at the requested corner (−3.0103 dB). The public first-order function is the canonical implementation used by higher-order and dynamic stages.

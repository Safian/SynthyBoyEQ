# HighCutFilter references

[W3C Audio EQ Cookbook](https://www.w3.org/TR/2021/NOTE-audio-eq-cookbook-20210608/), Working Group Note, 8 June 2021, adapted from Robert Bristow-Johnson. The LPF equations define the numerator convention. The bilinear substitution provides the independent warped-frequency check in [verification](verification.md).

[SciPy 1.18 buttap](https://docs.scipy.org/doc/scipy/reference/generated/scipy.signal.buttap.html) defines the normalized unit-cutoff Butterworth prototype used for the cascade reference. No SciPy dependency or copied code.

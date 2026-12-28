# HighCutFilter — mathematics

[Matched design](../../Biquad/docs/mathematics.md#matched-design). The numerator has unity at 0 Hz and the level Q at the corner. There is no zero at Nyquist: the analog curve has none either.

The one-pole form has its pole at exp(−ω) and is exact at 0 Hz and −3.0103 dB at the corner. Dynamic bands do not use these forms, see [DynamicEQ](../../DynamicEQ/docs/mathematics.md).

Pole conditions are owned by [Biquad](../../Biquad/README.md).

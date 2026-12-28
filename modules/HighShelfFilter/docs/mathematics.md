# HighShelfFilter — mathematics

[Matched design](../../Biquad/docs/mathematics.md#matched-design) with a fitted numerator, because no closed form with a free Q was found ([Vicanek](https://www.vicanek.de/articles/2poleShelvingFits.pdf) covers one fixed Q). The analog prototype has its poles at f√A and its zeros at f/√A, A = 10^(G/40), both with damping 1/(2Q). The cut is designed, since its poles lie below the corner, and the boost is its inverse. 0 Hz is exact; the full gain is reached above the audio range, as in the analog curve, not at Nyquist.

The fit points stay inside the audio range up to Q 1.5. From Q 3 they reach up to 0.499 of the sample rate, otherwise a zero can leave the unit circle. In between the limit moves over, so nothing jumps.

Pole conditions are owned by [Biquad](../../Biquad/README.md).

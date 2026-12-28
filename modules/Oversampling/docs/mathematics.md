# Oversampling — mathematical / formal model

Each octave uses the halfband low-pass h[t]=w(t) sin(πt/2)/(πt) for odd t, h[0]=1/2 and h[t]=0 for other even t, with a Kaiser window w. With S taps on the odd positions the filter spans 2S−1 taps and its delay is S−1 samples at the doubled rate. Both phases carry half of the unity DC gain. Interpolation zero-stuffs and scales by two; decimation keeps phase zero.

The outer pair (S=48) delays by 2·47 doubled-rate samples, which is 47 input samples. The inner pair (S=12) adds 2·11 quadruple-rate samples, which is 11 doubled-rate samples. One extra doubled-rate sample makes this 12, so the 4x path has 47+6=53 input samples. Ratio 1 has zero delay.

[References](references.md) · [Implementation](implementation.md)

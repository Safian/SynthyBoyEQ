# Mathematics

Drive d=10^((ceilingDb−thresholdDb)/20), ceiling c=10^(ceilingDb/20). At time n, P is the maximum |d x[k]| over k=n−L…n (L lookahead samples), and target t=min(1,c/P), treating silence as unity. Interpolate each channel target toward the smaller target by link ratio; the linked target never exceeds its own safe bound. Instant downward gain, exponential upward release g=t+(g_previous−t)e^(−1/(Fs τ)) when t≥g_previous. Thus g≤t and the delayed sample y=d x[n−L]g satisfies |y|≤c. The tree stores exact maxima for the last L+1 input values. This mathematical sample bound says nothing about reconstructed intersample peaks; see the distinct reconstruction model below.

## Eight-phase intersample bound

For driven input x'[n]=d x[n], each modeled fractional sample is a finite convolution with a normalized Blackman-windowed sinc phase h_p[j]. The interpolator uses 33 taps and eight phases, including an exact delayed integer phase. For p>0, h_p[j] is proportional to sinc(j−16+p/8) times the Blackman window and normalized to unity DC gain.

Let ε bound the error added to any output sample and let H=max_p sum_j |h_p[j]|. The guard uses c_guard=max(0,c cos(π/16)−εH). The finite grid can under-read a sinusoid whose peak lies between phase samples. The cosine factor is the worst sinusoidal phase offset at 8×. In OutputProcessing, ε covers triangular dither and rounding at the worst supported depth (1.5 LSB at 16 bits) plus the final float conversion. [ITU-R BS.1770-5, Annex 2](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I%21%21PDF-E.pdf#page=20)

Define B[n]=max(|x'[n]|, max_p sum_j |h_p[j] x'[n−j]|). The support is S=taps−1. With total delay D=lookahead+S, use P[n]=max B[k] over k=n−D…n. For each sample index i emitted at i+D, its gain g_i is at most min(1,c_guard/P[i+D]). Every interpolation window involving x'[i] occurs at k in [i,i+S], included in this maximum. For each window k, all contributing sample gains are therefore at most min(1,c_guard/B[k]). The triangle inequality bounds the pre-dither reconstruction by c_guard. Adding the bounded sample errors contributes at most εH to each modeled peak.

This bound applies to the specified finite filter in continuous wet processing with fixed controls. Absolute contributions discard cancellation and can cause extra attenuation, especially near Nyquist. The response of other meters is measured separately in [verification](verification.md).

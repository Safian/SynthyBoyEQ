# Mathematics

Drive d=10^((ceilingDb−thresholdDb)/20), ceiling c=10^(ceilingDb/20). At time n, P is the maximum |d x[k]| over k=n−L…n (L lookahead samples), and target t=min(1,c/P), treating silence as unity. Interpolate each channel target toward the smaller target by link ratio; the linked target never exceeds its own safe bound. The held gain drops at once and releases exponentially: h=t+(h_previous−t)e^(−1/(Fs τ)) when t≥h_previous, so h≤t.

The applied gain is g[n]=sum_k w[k] h[n−k] for k=0…L with w[k]≥0 and sum w=1. The weights are the convolution of three box averages with lengths N_i whose N_i−1 add up to L, split 0.404 : 0.335 : 0.261. The sample x[n−L] is inside the window of every h[n−k] with 0≤k≤L, so each of those gains is at most c/|d x[n−L]|, and so is their weighted mean. Thus the delayed sample y=d x[n−L]g satisfies |y|≤c. The tree stores exact maxima for the last L+1 input values. This mathematical sample bound says nothing about reconstructed intersample peaks; see the distinct reconstruction model below.

## Eight-phase intersample peak

For driven input x'[n]=d x[n], each modeled fractional sample is a finite convolution with a normalized Blackman-windowed sinc phase h_p[j]. The interpolator uses 33 taps and eight phases, including an exact delayed integer phase. For p>0, h_p[j] is proportional to sinc(j−16+p/8) times the Blackman window and normalized to unity DC gain.

Let ε bound the error added to any output sample and let H=max_p sum_j |h_p[j]|. The guard uses c_guard=max(0,c m cos(π/16)−εH). The finite grid can under-read a sinusoid whose peak lies between phase samples. The cosine factor (0.17 dB) is the worst sinusoidal phase offset at 8×. The margin m is 0.2 dB: a longer reconstruction filter reads up to 0.15 dB more on full-band noise, see [verification](verification.md#independent-post-dither-true-peak-check). Limiting therefore starts about 0.4 dB below the threshold. In OutputProcessing, ε covers triangular dither and rounding at the worst supported depth (1.5 LSB at 16 bits) plus the final float conversion. [ITU-R BS.1770-5, Annex 2](https://www.itu.int/rec/R-REC-BS.1770-5-202311-I/en)

The detector reads T[n]=max(|x'[n]|, |x'[n−16]|, max_p |sum_j h_p[j] x'[n−j]|), the largest interpolated magnitude, as BS.1770 meters do. The support is S=taps−1. With total delay D=lookahead+S, use P[n]=max T[k] over k=n−D…n. The gain of sample i, emitted at i+D, is the weighted mean of the held gains over the smoothing span W=max(lookahead,8) before it. Each of these is at most min(1,c_guard/P).

For W≤lookahead every interpolation window that involves x'[i] is inside all of these maxima. When the gain is constant over a window, its output peak is at most c_guard. When the gain changes inside a window, the taps no longer cancel exactly and the peak can exceed c_guard. W keeps such changes gradual. With a one-sample gain step the overshoot reached 0.35 dB, with W=8 none was left, see [verification](verification.md). This is a measured property, not a bound.

An earlier version used B[n]=max_p sum_j |h_p[j] x'[n−j]|, which bounds the peak under any gain change. It ignores cancellation, and since sum_j |h_p[j]| reaches 2.37, it reads up to 7.5 dB too much for slowly changing signals. Low frequencies were turned down below the threshold.

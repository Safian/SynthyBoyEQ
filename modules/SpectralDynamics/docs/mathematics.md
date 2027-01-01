# SpectralDynamics — mathematical / formal model

For even N, hop H=N/R with R in {4,2} and slack S (N/64 from 2048 points up, 0 below): h[n]=0.5-0.5 cos(2π(n-S)/(N-2S)) for S≤n<N-S and 0 outside, and w[n]=sqrt(h[n]·(R/2)/Σ_j h[(n+jH) mod N]). With S=0 this is the square root of a Hann window. The squared windows of R shifted frames add up to R/2 for every S, so the synthesis window is 2w/R. Conjugate bin pairs get the same real gain. Zero correction reconstructs the input with N samples of delay. Envelope rate Fs/H.

## Band level

Bin k covers the cell [k, k+1). Its band B_k is centred on the cell middle and max(3, k(2^(1/12)-2^(-1/12))) cells wide; P(B) is the sum of |X_j|² over the covered parts of the cells. With Σw²=N/2, a full-scale sine reads 0 dB in L_k = 10 log10(8 P(B_k)/N²). Dividing by Σw² instead of (Σw)² removes the equivalent noise bandwidth of the window.

## Threshold

Manual: x_k = L_k − T − t·log2(max(f_k,20)/1000), with threshold T and tilt t.

Adaptive: A_k is one octave wide (at least three times B_k). The excess is E_k = 10 log10( (P(B_k)/|B_k|) / ((P(A_k)−P(B_k))/(|A_k|−|B_k|) + floor) ) and x_k = E_k − max(3, 6 + t·log2(max(f_k,20)/1000)), for L_k above −100 dB.

## Gain

r_k is the soft-knee reduction of x_k with the given ratio and a 6 dB knee, at most |range|. Auto Range takes min(r_k, max(0,E_k)+3). Attack and release follow r_k per frame. The range weight m_k is 1 inside [lowHz, highHz] and falls as a smoothstep over 1/3 octave outside; an end at its default is open. With s_k = e_k·m_k (e_k the followed reduction), Density d<1 gives s'_k = max_j s_j·2^(−|log2(f_k/f_j)|/W), W=(1−d)·0.5 octave, computed by a forward and a backward pass. The bin gain is G_k = sign(range)·min(s'_k, |range|·m_k) dB. Delta applies 1−10^(G_k/20) instead of 10^(G_k/20).

The level, the excess, the envelopes and G are computed on points: every bin up to 255, then steps of ⌊k/128⌋ bins, which is 1/89 octave or less. About 15 points lie inside B_k, so L_k is smooth between them. The dB gain and the factor of the bins between two points follow a straight line. The test keeps the gain at such bins within 0.3 dB of the law evaluated at the bin itself.

## Stereo and external detector

Linking replaces |X_k|² by max(|X_L,k|², |X_R,k|²). The external mode takes these powers from the external source.

[References](references.md) · [Implementation](implementation.md)

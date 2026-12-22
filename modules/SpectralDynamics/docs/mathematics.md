# SpectralDynamics — mathematical / formal model

For even N, w[n]=sqrt(0.5-0.5 cos(2πn/N)), H=N/2; w[n]^2+w[n+H]^2=1. Multiply FFT bins by identical gains for conjugate pairs, inverse FFT and overlap-add. Zero range reconstructs with N samples of causal delay including initial zero-padding. Envelope rate Fs/H. Tilt adds d log2(max(f,20)/1000) to threshold.

[References](references.md) · [Implementation](implementation.md)

## Gain-neighborhood smoothing

Let g_k be raw signed gain in dB. Prefix sums P_j = Σ_(k<j) g_k permit a box average A_r(k) = (P_(hi+1)−P_lo)/(hi−lo+1), with lo/hi clipped to the active band and radius r. The continuous requested radius R = (1−density) R_max comes from the [parameter contract](../parameters.json). For r=floor(R) and β=R−r, interpolate (1−β)A_r(k)+β A_(r+1)(k), clamped to the signed gain interval. Outside the mask the gain remains zero. Convert to linear amplitude only after smoothing. This is a fixed-bin candidate, not a constant-Q auditory band model.

## Stereo linking

For each bin, the linked detector input is max(|X_L[k]|, |X_R[k]|) multiplied by the existing coherent amplitude normalization. One envelope and signed gain determine G[k], applied equally to both complex spectra before reconstruction. A fixed interchannel scalar ratio is preserved by linear reconstruction under these shared gains.

## Automatic threshold and range candidates

With automatic threshold, update the per-bin reference r_k using [the shared log-level recurrence](../../EnvelopeFollower/docs/mathematics.md#slow-reference-and-exponential-mean) at F_u=Fs/H. Until initialization use zero correction. The base threshold is clamp(r_k + margin) in the canonical threshold domain; then add the existing tilt. Without the mode use the manual base threshold.

For automatic range let g_k be the signed correction requested by the existing gain law under the manual hard cap. Track m_k = EMA(|g_k|), starting from zero, at the same frame rate. Set C_k=min(|R_manual|, m_k+headroom) and g'_k=sign(g_k) min(|g_k|, C_k). Apply the existing frequency-neighborhood smoothing afterwards. The final correction remains inside the signed manual range even though smoothing can move a bin away from its own raw adaptive cap. The goal is to restrain abrupt deep correction while allowing sustained demand to increase the cap; it is not a psychoacoustic model. All constants are from the [canonical schema](../parameters.json).

0.2.0 external mode substitutes the calibrated external STFT magnitude for the program magnitude in the existing detector law. For linking, use max(|E_L[k]|, |E_R[k]|); reconstruction remains G[k] X_c[k] on each program channel. Unavailable frames use G[k]=1. See [implementation](implementation.md).

# PhaseProcessing — mathematical / formal model

Hermitian real magnitude samples, inverse DFT, centered truncation and symmetric cosine window give h[m-k]=h[m+k]. H(e^jw)=exp(-jwm)A(w), A real; latency m=(taps-1)/2. Magnitude is approximated, and phase can flip at sign changes.

[References](references.md) · [Implementation](implementation.md)

## Causal cepstral approximation

For an even FFT grid N, form an even log magnitude L[k] = ln(max(10⁻⁸, M[k])) and c[n] = IDFT(L). Construct a causal real cepstrum c_min by retaining c[0] and c[N/2], doubling c[n] for 0 < n < N/2, and setting the remaining coefficients to zero. Reconstruct H[k] = exp(DFT(c_min)), then h[n] = IDFT(H). Keep the first T causal impulse taps. This approximates the minimum-phase solution implied by the log-magnitude/phase relation, subject to sampled-cepstrum circular aliasing, floor, and finite truncation error; truncation need not preserve strict minimum-phase zero locations. It has no explicit centered impulse delay, but the phase and group delay are frequency-dependent. See [references](references.md). The analog-magnitude target itself is described by [ParametricEQ mathematics](../../ParametricEQ/docs/mathematics.md).

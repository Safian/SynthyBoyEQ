# PhaseProcessing — mathematical / formal model

Hermitian real magnitude samples, inverse DFT, centered truncation and symmetric cosine window give h[m-k]=h[m+k]. H(e^jw)=exp(-jwm)A(w), A real; latency m=(taps-1)/2. Magnitude is approximated, and phase can flip at sign changes.

[References](references.md) · [Implementation](implementation.md)

## Delayed window design

For a spectrum T[k] on k = 0..N/2 with Hermitian extension, c[n] = IDFT(T). The filter with delay D and length L is h[i] = c[(i - D) mod N] w(i), with w(i) = 0.5 + 0.5 cos(pi |i - D| / R), R = D + 1 before the delay and L - D from it on. A real T and D = (L - 1)/2 give the linear-phase case.

## Partitioned overlap-save

With B-sample blocks, H_p = DFT_2B of the taps [o + pB, o + (p + 1)B) followed by B zeros, and X_b = DFT_2B of input blocks b-1 and b. The last B samples of IDFT(sum_p H_p X_(b-p)) equal the direct convolution with those taps, delayed by o, over block b. See [references](references.md).

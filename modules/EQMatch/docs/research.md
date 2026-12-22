# EQMatch — research and alternatives

The initial greedy Bell search spends a band approximating a plateau and can leave large errors near the edges. The revised search adds monotonic shelf candidates and refines gains with bounded coordinate descent. It uses the public playback coefficients to avoid drift between the fitter and the applied bank. Ordering by descending residual enables early rejection of candidates with excessive squared error.

The [host comparison](benchmarks.md) evaluates the two complete searches together. It does not isolate the effect of each change. The off-grid shelf fixture benefited more than the fast oscillating target. Frequency and Q remain discrete and there is no guarantee of a global minimum.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md) · [References](references.md)

# EQMatch — mathematical / formal model

Target d_i = amount*(reference_i-source_i). Minimize sum_i (d_i - sum_j 20 log10|H_j(f_i)|)^2. Use a log-spaced grid for equal log-frequency weights.

Each greedy iteration searches the sampled centers in descending absolute residual order. Bell candidates use Q in {0.5, 1, 2, 4, 8} and multiply the gain-limited local residual by 0.5, 1 or 1.5. Low and high shelves use Q = √0.5 and twice the local residual because the transition frequency is at half the shelf gain in dB. All gains are bounded by the EQ contract. A candidate is rejected as soon as its partial sum of squared errors cannot beat the incumbent by more than 1e-10 dB². This pruning is valid because every remaining summand is nonnegative.

After greedy selection, five coordinate passes revisit all gains in selection order with decreasing step sizes (1, 0.5, 0.25, 0.125 and 0.0625 dB). Each trial adds back the current filter response in dB and subtracts the response of the proposed replacement. Only strict improvements beyond the same tolerance are accepted. For N points and B requested bands the upper bound is 17NB greedy candidates and 10B gain trials, with at most N response evaluations per candidate and five additional scans per accepted band for the old responses.

[References](references.md) · [Implementation](implementation.md)

## Capture and smoothing

For frame t, update mean squared amplitude P_t = P_(t−1) + (a_t²−P_(t−1))/t. Convert to dB with 10 log10(max(P, 10^-30)). Average the resulting dB values over grid points within the selected log2-frequency radius. Source and reference use the same grid and smoothing rule.

## Uniform FFT grid adapter

For capture frequency f, fractional bin index is f/(Fs/2) times (bins-1). Interpolate the squared coherent amplitudes of adjacent bins and pass the square root to the existing power accumulator. This is a simple interpolation candidate, not an energy-preserving band integration.

For optional offline conversion, the normalized weighted sum at output index m uses input position m/r, cutoff c=0.94 min(1,r), radius R=ceil(16/c), and kernel c sinc(c d) [1+cos(pi d/R)]/2 for |d|<R (sinc uses pi normalization). Normalize by the sum of available weights at boundaries. This is a finite low-pass interpolation candidate; see [implementation](implementation.md).

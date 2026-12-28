# EQMatch — mathematical / formal model

Target d_i = amount*(reference_i-source_i). The MPC adapter first subtracts the median of reference_i-source_i over the used frequency range (`matchLevelOffset`), so two recordings of equal tone at different levels need no bands.

With `MatchLimits` (defaults 30 Hz, 16 kHz, +12 dB, -12 dB) d_i = amount*w(f_i)*s(reference_i-source_i). The soft limit s leaves values up to half of the limit L unchanged and continues with sign(x)[L/2+(L/2) tanh((|x|-L/2)/(L/2))], with L the boost or cut limit. The weight w is 1 inside the range and a raised cosine to 0 over 1/3 octave outside it. Candidates are centred inside the range and every band gain is clamped to the two limits. Minimize sum_i (d_i - sum_j 20 log10|H_j(f_i)|)^2. Use a log-spaced grid for equal log-frequency weights.

Each greedy iteration searches the sampled centers in descending absolute residual order. Bell candidates use Q in {0.5, 1, 2, 4, 8} and multiply the gain-limited local residual by 0.5, 1 or 1.5. Low and high shelves use Q = √0.5 and twice the local residual because the transition frequency is at half the shelf gain in dB. All gains are bounded by the EQ contract. A candidate is rejected as soon as its partial sum of squared errors cannot beat the incumbent by more than 1e-10 dB². This pruning is valid because every remaining summand is nonnegative.

After greedy selection, five coordinate passes revisit all gains in selection order with decreasing step sizes (1, 0.5, 0.25, 0.125 and 0.0625 dB). Each trial adds back the current filter response in dB and subtracts the response of the proposed replacement. Only strict improvements beyond the same tolerance are accepted. For N points and B requested bands the upper bound is 17NB greedy candidates and 10B gain trials, with at most N response evaluations per candidate and five additional scans per accepted band for the old responses.

[References](references.md) · [Implementation](implementation.md)

## Capture and smoothing

A frame has a level: its window-weighted mean square in dBFS (both channels averaged). Frames under −70 dBFS are dropped. The others are summed in 1 dB level steps; at read time the steps whose mean level lies more than 20 dB below the mean of all kept frames are left out, so the result does not depend on the order of the material. P is the mean squared amplitude of the remaining frames. Convert to dB with 10 log10(max(P, 10^-30)). Average the resulting dB values over grid points within the selected log2-frequency radius. Source and reference use the same grid and smoothing rule.

## Uniform FFT grid adapter

The band of a grid point reaches to the geometric mean with each neighbour (the end points mirror their one neighbour; the top is limited to Fs/2). Bin i covers (i±½) times the bin spacing. The value is the sum of squared amplitudes weighted by the overlap with the band, divided by the total overlap: band power per bin, on the same scale as one bin. A band narrower than the bin spacing interpolates the two bins around the point.

For optional offline conversion, the normalized weighted sum at output index m uses input position m/r, cutoff c=0.94 min(1,r), radius R=ceil(16/c), and kernel c sinc(c d) [1+cos(pi d/R)]/2 for |d|<R (sinc uses pi normalization). Normalize by the sum of available weights at boundaries. This is a finite low-pass interpolation candidate; see [implementation](implementation.md).

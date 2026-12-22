# Mathematical foundation

For window w_i, FFT X_k of w_i x_i, N samples, C=Σw_i and U=Σw_i², coherent one-sided peak amplitude A_k=d_k |X_k|/C and mean-square bin energy P_k=d_k |X_k|²/(N U). d_k=1 at DC and Nyquist, 2 elsewhere. The amplitude is calibrated for bin-centered tones; adjacent leakage bins are not independent tone amplitudes. By Parseval, ΣP_k=Σ(w_i² x_i²)/U. Distinguish this from summing coherent amplitudes squared. Window functions are periodic (i/N). Display smoothing uses EMA on A² with coefficient exp(−elapsedMs/smoothingMs), then 10 log10; the held peak is the maximum raw amplitude dB. Display tilt adds t log2(f/1000 Hz) (DC uses first nonzero bin). Peak interpolation uses a quadratic through three neighboring log-amplitude values; clamp the fractional-bin offset to ±0.5. No zero-padding or exact spectral estimator claim.

## Collision heuristic

For each non-DC bin, flag if both amplitudes are positive, both coherent-amplitude dB values exceed or equal the caller floor and their absolute dB difference does not exceed the caller tolerance. This is a relative-level overlap indicator, not a masking model. Inputs must share FFT size, sample rate, window calibration and suitable time alignment.

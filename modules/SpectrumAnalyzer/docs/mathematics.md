# Mathematical foundation

For window w_i, FFT X_k of w_i x_i, N samples, C=Σw_i and U=Σw_i², coherent one-sided peak amplitude A_k=d_k |X_k|/C and mean-square bin energy P_k=d_k |X_k|²/(N U). d_k=1 at DC and Nyquist, 2 elsewhere. The amplitude is calibrated for bin-centered tones; adjacent leakage bins are not independent tone amplitudes. By Parseval, ΣP_k=Σ(w_i² x_i²)/U. Distinguish this from summing coherent amplitudes squared. Window functions are periodic (i/N). Display smoothing uses EMA on A² with coefficient exp(−elapsedMs/smoothingMs), then 10 log10; the held peak is the maximum raw amplitude dB. Display tilt adds t log2(f/1000 Hz) (DC uses first nonzero bin). Peak interpolation uses a quadratic through three neighboring log-amplitude values; clamp the fractional-bin offset to ±0.5. `findPeakNear` takes the nearest peak whose prominence (its height over the higher of the two valleys that part it from anything higher, not below the given floor) is at least half the largest one within reach, so the ripples of a noise floor beside a tone do not count. No zero-padding or exact spectral estimator claim.

## Peak level from bin power

A sine of amplitude A centered on a bin has P=A²·C²/(2·N·U). `sineOffsetDb` is 10 log10(2·N·U/C²), the 3.01 dB from RMS to peak plus the noise bandwidth of the window (1.76 dB for Hann). Added to 10 log10 P it gives the peak level on that bin, the scale of the Spectrum view.

## Points on a log-frequency axis

M points lie at f_i=f_0·(f_1/f_0)^(i/(M−1)). Point i owns the bins from f_(i−1/2) up to, not including, f_(i+1/2); the outer edges are f_0 and f_1. Every bin of the range therefore has exactly one owner. A level is the maximum over the owned bins, an energy is their sum. A point without a bin of its own interpolates between its two neighbours. Reading only the bins next to the point center, as before, drew a 10 kHz sine more than 50 dB too low at an FFT size of 2048.

The maximum of several noise bins lies above their mean. Noise therefore reads higher where a point owns many bins, by a few dB at the top of the range.

## Collision heuristic

For each non-DC bin, flag if both amplitudes are positive, both coherent-amplitude dB values exceed or equal the caller floor and their absolute dB difference does not exceed the caller tolerance. This is a relative-level overlap indicator, not a masking model. Inputs must share FFT size, sample rate, window calibration and suitable time alignment.

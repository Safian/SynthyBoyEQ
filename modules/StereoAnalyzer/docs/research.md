# Stereo analysis reference

The [SciPy 1.18 CSD notes](https://docs.scipy.org/doc/scipy/reference/generated/scipy.signal.csd.html) give cross-spectrum scaling and real-signal one-sided conventions. The comparison here uses one window without detrending. Multiplying density by bin width Fs/N gives power per bin. Taking the real part removes the choice of conjugation order. Signed correlation distinguishes polarity reversal, unlike magnitude-squared coherence. No third-party implementation is included.

Keep the production FFT cross-products. The independent alternative directly transforms mid and side samples with the periodic Hann window expressed as sin²(πi/N). It avoids deriving M/S from cross-products and makes a suitable sparse reference, but evaluating every frequency by direct summation costs quadratic time. The FFT also retains channel correlation without extra transforms.

# EnvelopeFollower — baseline mathematics

Peak envelope y=a*y_prev+(1-a)*abs(x), a=exp(-1000/(Fs*t_ms)); attack when input exceeds envelope, release otherwise. At one time constant, step response reaches 1-exp(-1).

## RMS mode

A mean square with its own exponential window, m=w·m_prev+(1−w)·x², w=exp(−1000/(Fs·rmsWindowMs)), then the attack/release recurrence above on √m. The reading of a steady sine is its RMS (−3.01 dB at full scale) for every attack and release. The window is exponential, not rectangular; its ripple grows below about 100 Hz.

## Adaptive timing

The output is y=max(f,s) with a fast stage f and a sustained stage s. Let x be the detector input and ρ the rise ratio.

- Attack, x>y: f=c y+(1−c)x. For x>ρy, c belongs to the attack time multiplied by the fast factor, otherwise to the attack time.
- Release, x≤y: f=r f+(1−r)x with the release time.
- Always: s=q s+(1−q)min(f,ρx), where q belongs to the release time multiplied by the slow factor.

A hit of length t fills s to about 1−e^(−t/(4R)) for release time R and factor 4, so most of the recovery runs with R. After a sustained level s is full and the recovery takes 4R per time constant. The cap at f and the factor ρ keep the dips of a waveform from emptying s; for a sine it settles at 0.84 of the peak. During silence x=0, so s only decays. All coefficients are computed during configuration. Ratios operate on amplitudes (the RMS reading for RMS). Zero time remains instantaneous. See [parameter contract](../parameters.json) for numerical choices.

## Slow reference and exponential mean

At update rate F_u and time constant τ_ms, a = exp(−1000/(F_u τ_ms)); zero time means a=0. The mean is m_k = a m_(k−1)+(1−a)x_k. For a signed log-level reference, the first finite level at or above the caller's silence floor initializes m directly; subsequent valid levels update the recurrence, and sub-floor/nonfinite observations hold the reference. Before initialization there is no reference. The caller owns the threshold domain and gain law. This recurrence serves the spectral owner.

## Program reference

The reference of a single detector waits until `settle` consecutive updates were at or above the floor. The next level initializes it, and the n-th level moves it by max(1/n,1−a) of the difference. It is a cumulative mean at first and the exponential mean later. Levels below the floor hold it. Levels more than the gate below it hold it as well, unless `hold` such updates have passed without a louder one: then the quieter level is the new program and the mean follows it.

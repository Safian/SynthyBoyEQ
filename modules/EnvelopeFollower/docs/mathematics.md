# EnvelopeFollower — baseline mathematics

Peak envelope y=a*y_prev+(1-a)*abs(x), a=exp(-1000/(Fs*t_ms)); attack when input exceeds envelope, release otherwise. At one time constant, step response reaches 1-exp(-1).

## RMS mode

Use the same attack/release recurrence on squared input and return √y. The time constants act on mean-square energy, so the amplitude-domain step response is the square root of the peak recurrence, not the same curve. Equal attack/release makes a one-pole exponential RMS detector, not a rectangular-window RMS.

## Adaptive timing candidate

For a strong rise (detector input divided by envelope exceeds the configured rise ratio), use the attack constant multiplied by the fast factor. For a deep fall (input below the configured fraction of the envelope), use release multiplied by the slow factor. Otherwise use the manual constants. All four exponential coefficients are computed during configuration. Ratios operate in the detector domain (energy for RMS). Zero time remains instantaneous. See [parameter contract](../parameters.json) for numerical choices.

## Slow reference and exponential mean

At update rate F_u and time constant τ_ms, a = exp(−1000/(F_u τ_ms)); zero time means a=0. The mean is m_k = a m_(k−1)+(1−a)x_k. For a signed log-level reference, the first finite level at or above the caller's silence floor initializes m directly; subsequent valid levels update the recurrence, and sub-floor/nonfinite observations hold the reference. Before initialization there is no reference. The caller owns the threshold domain and gain law. This same recurrence is shared by the dynamic and spectral owners.

# Mathematical foundation

For analog Butterworth order n, the squared low-pass magnitude is 1/(1+x^(2n)), where x=Ω/Ωc; high-pass replaces x by 1/x. A bilinear transform with Ωc=2Fs tan(πfc/Fs) prewarps the specified corner. Use section Q_k=1/[2 sin((2k−1)π/(2n))], k=1…floor(n/2), and a real pole for odd order. At fc the magnitude is 1/√2. The nominal UI step is specified by the [parameter contract](../parameters.json); the asymptotic analog attenuation per order is 20 log10(2) dB/oct, not exactly 6. Digital frequency warping changes the slope near Nyquist.

## Fractional power building block

For x=s/(2Fs), set a=tan(π f_low/Fs), b=tan(π f_high/Fs), R=b/a. For exponent α∈[−1,1], with N log-spaced factors, use z_i=a R^((i+1/2−α/2)/N), p_i=a R^((i+1/2+α/2)/N), i=0…N−1. The transfer ∏(x+z_i)/(x+p_i) approximates a scaled x^α in the design interval. Bilinear substitution x=(1−z⁻¹)/(1+z⁻¹) gives first-order digital factors; pair adjacent factors to form real SOS. Distribute normalization at pivot equally among sections. Finite pole/zero endpoints regularize DC and Nyquist; exact power-law response outside the interior is not claimed. Source for the approximation family: [references](references.md).

## Continuous cut and Brickwall target

Extend the magnitude law above to a real positive nominal order n = slope / integer-order UI step, using the prewarped frequency ratio x = tan(π f/Fs) / tan(π fc/Fs). For high-pass invert x. Define u = 2 n ln(x); calculate magnitude as exp(−softplus(u)/2), with softplus(u) = max(0,u) + ln(1 + exp(−|u|)). DC and Nyquist use their analytic limits. This is a continuous extension of the **magnitude** law, not a proof of a finite rational fractional-order transfer function. Integer orders agree with the corresponding digital Butterworth target. The nominal asymptotic slope does not equal every local slope near the corner or Nyquist.

Brickwall target: unit amplitude on the passband, zero on the stopband, half amplitude at the discontinuity. A finite linear-phase windowed FIR approximates this target; its realized transition and stopband are not ideal. See [PhaseProcessing mathematics](../../PhaseProcessing/docs/mathematics.md).

# Mathematical foundation

For analog Butterworth order n, the squared low-pass magnitude is 1/(1+x^(2n)), where x=Ω/Ωc; high-pass replaces x by 1/x. The sections are the matched [low cut](../../LowCutFilter/docs/mathematics.md) and [high cut](../../HighCutFilter/docs/mathematics.md). Use section Q_k=1/[2 sin((2k−1)π/(2n))], k=1…floor(n/2), and a real pole for odd order. At fc the magnitude is 1/√2. The nominal UI step is specified by the [parameter contract](../parameters.json); the asymptotic analog attenuation per order is 20 log10(2) dB/oct, not exactly 6.

The Q of the band scales the sharpest section only, Q_1·Q/0.7071. Q 0.7071 is therefore the plain Butterworth cut, and the level at the corner moves by Q/0.7071. One pole has no resonance. Scaling this one section is a choice of this project.

## Fractional power building block

For exponent α with 0<α≤1 and N factors between f_low and f_high, R=f_high/f_low, the zeros are at f_low·R^((i+1/2−α/2)/N) and the poles at f_low·R^((i+1/2+α/2)/N), i=0…N−1. Each becomes exp(−2πf/Fs), and adjacent factors are paired to real sections. Towards Nyquist the common error of these factors is smooth, so one more numerator section, [fitted](../../Biquad/docs/mathematics.md#matched-design) from 20 Hz to 0.4535 Fs, removes it. It also sets 0 dB at the pivot within the accuracy of the fit. A negative exponent is the exact inverse. Source for the approximation family: [references](references.md).

## Continuous cut and Brickwall target

Extend the magnitude law above to a real positive nominal order n = slope / integer-order UI step, using the frequency ratio x = f/fc. For high-pass invert x. Define u = 2 n ln(x); calculate magnitude as exp(−softplus(u)/2), with softplus(u) = max(0,u) + ln(1 + exp(−|u|)). 0 Hz uses its analytic limit. Q acts as on the sharpest section, with Q_1 = 1/[2 sin(π/(2n))]; between orders 1 and 2 its effect fades out. This is a continuous extension of the **magnitude** law, not a proof of a finite rational fractional-order transfer function. Integer orders are the analog Butterworth curve. The nominal slope does not equal every local slope near the corner.

Brickwall target: unit amplitude on the passband, zero on the stopband, half amplitude at the discontinuity. A finite linear-phase windowed FIR approximates this target; its realized transition and stopband are not ideal. See [PhaseProcessing mathematics](../../PhaseProcessing/docs/mathematics.md).

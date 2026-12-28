# Biquad — baseline mathematics

Normalized second-order transfer H(z)=(b0+b1 z^-1+b2 z^-2)/(1+a1 z^-1+a2 z^-2). TDF-II uses y=b0*x+s1; s1=b1*x-a1*y+s2; s2=b2*x-a2*y. Jury conditions for real second order: |a2|<1 and 1±a1+a2>0. Fixed coefficient only.

## Matched design

The [shared helpers](../include/Biquad/MatchedDesign.h) build sections that follow an analog magnitude up to Nyquist, after [Vicanek, Matched Second Order Digital Filters, 2016](https://www.vicanek.de/articles/BiquadFits.pdf). A bilinear section squeezes the curve towards Nyquist instead.

- With p = sin²(ω/2), the squared magnitude of 1 + c1 z⁻¹ + c2 z⁻² is a quadratic in p. A filter magnitude is the quotient of two such quadratics.
- The poles come from the analog impulse response, z = exp(sT). With r = exp(−ζω), θ = ω√(1−ζ²), S = sinh²(ζω/2) and h = sin²(θ/2), the denominator quadratic is 16r²[(S+h)² + 2p(S − h·cosh(ζω)) + p²]. For two real poles h = −sinh²(ω√(ζ²−1)/2). This form has no cancellation at low frequencies.
- The numerator quadratic is chosen by the filter type, then factored: with s0 and s1 the square roots of its values at p = 0 and p = 1, W = (s0+s1)/2, n0 = (W + √(W² − c2/4))/2, n1 = (s0−s1)/2, n2 = c2/(16 n0). Here c2 is the coefficient of p².
- Where no closed form exists, `fit` finds the quadratic with the smallest relative error on a fixed number of points. The value at 0 Hz is exact. It is a linear least-squares problem, repeated eight times with more weight on the largest error, and has no random start.
- `inverse` swaps poles and zeros. A cut made that way cancels its boost exactly. This step is a choice of this project and not part of the paper.

The [analog prototypes](../include/Biquad/AnalogPrototype.h) are the reference of the fits, of the tests and of the phase modes. The reached accuracy is in the [EQ reference](../../../docs/engineering/eq-reference.md#measured-filter-accuracy).

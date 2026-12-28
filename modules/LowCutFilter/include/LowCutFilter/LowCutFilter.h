#pragma once
#include <Biquad/MatchedDesign.h>
namespace synthyboy::dsp {
// Follow the analog high pass up to Nyquist, exact at 0 Hz and at the corner.
inline std::optional<BiquadCoefficients> lowCut(double fs,double f,double q) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0)return {};
 const double p=matched::position(fs,f);const auto poles=matched::impulseInvariant(2*pi*f/fs,1/(2*q));
 return matched::section({0,0,q*q*poles.square.at(p)/(p*p)},poles);
}
inline std::optional<BiquadCoefficients> firstOrderLowCut(double fs,double f) noexcept {
 if(!validFrequency(fs,f))return {};
 const double w=2*pi*f/fs,r=std::exp(-w),d=std::expm1(-w),b=std::sqrt((d*d/matched::position(fs,f)+4*r)/8);
 return normalize(b,-b,0,1,-r,0);
}
}

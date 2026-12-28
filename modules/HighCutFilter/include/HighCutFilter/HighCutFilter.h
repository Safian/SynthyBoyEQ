#pragma once
#include <Biquad/MatchedDesign.h>
namespace synthyboy::dsp {
// Follow the analog low pass up to Nyquist, exact at 0 Hz and at the corner.
inline std::optional<BiquadCoefficients> highCut(double fs,double f,double q) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0)return {};
 const double p=matched::position(fs,f);const auto poles=matched::impulseInvariant(2*pi*f/fs,1/(2*q));
 const double dc=poles.square.c0;
 return matched::section({dc,std::max(-dc,(q*q*poles.square.at(p)-dc)/p),0},poles);
}
inline std::optional<BiquadCoefficients> firstOrderHighCut(double fs,double f) noexcept {
 if(!validFrequency(fs,f))return {};
 const double w=2*pi*f/fs,r=std::exp(-w),d=std::expm1(-w),p=matched::position(fs,f);
 const double end=std::sqrt(std::max(0.,(d*d*(2*p-1)+4*r*p)/(2*p)));   // magnitude of the numerator at Nyquist
 return normalize((end-d)/2,(-d-end)/2,0,1,-r,0);
}
}

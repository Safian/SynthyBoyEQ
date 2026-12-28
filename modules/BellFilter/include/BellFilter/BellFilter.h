#pragma once
#include <Biquad/MatchedDesign.h>
namespace synthyboy::dsp {
// Follows the analog bell up to Nyquist: exact at 0 Hz and at the centre, with the maximum at the centre. A cut is the
// inverse of the boost, so both cancel.
inline std::optional<BiquadCoefficients> bell(double fs,double f,double q,double g) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0||!std::isfinite(g)) return {};
 const double power=std::pow(10.0,std::abs(g)/10),p=matched::position(fs,f);
 const auto poles=matched::impulseInvariant(2*pi*f/fs,1/(2*q*std::pow(power,.25)));
 if(g==0)return matched::flat(poles);
 const double value=power*poles.square.at(p)-poles.square.c0,slope=power*poles.square.slopeAt(p)*p;
 const auto boost=matched::section({poles.square.c0,(2*value-slope)/p,(slope-value)/(p*p)},poles);
 return !boost||g>0?boost:matched::inverse(*boost);
}
}

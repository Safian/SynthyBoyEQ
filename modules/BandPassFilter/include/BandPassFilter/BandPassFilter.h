#pragma once
#include <Biquad/MatchedDesign.h>
namespace synthyboy::dsp {
// Follows the analog band pass up to Nyquist: zero at 0 Hz, 0 dB and the maximum at the centre.
inline std::optional<BiquadCoefficients> bandPass(double fs,double f,double q) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0)return {};
 const double p=matched::position(fs,f);const auto poles=matched::impulseInvariant(2*pi*f/fs,1/(2*q));
 const double value=poles.square.at(p),slope=poles.square.slopeAt(p)*p;
 return matched::section({0,(2*value-slope)/p,(slope-value)/(p*p)},poles);
}
}

#pragma once
#include <Biquad/Biquad.h>
namespace synthyboy::dsp {
inline std::optional<BiquadCoefficients> highCut(double fs,double f,double q) noexcept {
 const auto terms=prepareBiquadQ(fs,f,q);if(!terms)return {};
 const auto [c,a]=*terms;
 double t=(1-c)*.5;return normalize(t,2*t,t,1+a,-2*c,1-a);
}
inline std::optional<BiquadCoefficients> firstOrderHighCut(double fs,double f) noexcept {
 if(!validFrequency(fs,f))return {};
    const double t=std::tan(pi*f/fs);return normalize(t,t,0,1+t,t-1,0);
}
}

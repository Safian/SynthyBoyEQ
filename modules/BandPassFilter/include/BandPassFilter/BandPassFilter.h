#pragma once
#include <Biquad/Biquad.h>
namespace synthyboy::dsp {
inline std::optional<BiquadCoefficients> bandPass(double fs,double f,double q) noexcept {
 const auto terms=prepareBiquadQ(fs,f,q);if(!terms)return {};
 const auto [c,a]=*terms;
 return normalize(a,0,-a,1+a,-2*c,1-a);
}
}

#pragma once
#include <Biquad/Biquad.h>
namespace synthyboy::dsp {
inline std::optional<BiquadCoefficients> bell(double fs,double f,double q,double g) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0||!std::isfinite(g)) return {};
 double w=2*pi*f/fs,c=std::cos(w),a=std::sin(w)/(2*q);
 double A=std::pow(10.0,g/40); return normalize(1+a*A,-2*c,1-a*A,1+a/A,-2*c,1-a/A);
}
}

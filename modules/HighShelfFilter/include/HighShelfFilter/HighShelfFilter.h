#pragma once
#include <Biquad/Biquad.h>
namespace synthyboy::dsp {
inline std::optional<BiquadCoefficients> highShelf(double fs,double f,double q,double g) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0||!std::isfinite(g)) return {};
 double w=2*pi*f/fs,c=std::cos(w),a=std::sin(w)/(2*q);
 double A=std::pow(10.0,g/40), v=2*std::sqrt(A)*a;return normalize(A*((A+1)+(A-1)*c+v),-2*A*((A-1)+(A+1)*c),A*((A+1)+(A-1)*c-v),(A+1)-(A-1)*c+v,2*((A-1)-(A+1)*c),(A+1)-(A-1)*c-v);
}
}

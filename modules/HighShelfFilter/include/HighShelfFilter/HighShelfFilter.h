#pragma once
#include <Biquad/ShelfDesign.h>
namespace synthyboy::dsp {
inline std::optional<BiquadCoefficients> highShelf(double fs,double f,double q,double g) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0||!std::isfinite(g)) return {};
 return matched::highShelf(fs,f,q,g);
}
}

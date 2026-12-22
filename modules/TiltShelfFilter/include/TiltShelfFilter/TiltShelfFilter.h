#pragma once
#include <LowShelfFilter/LowShelfFilter.h>
#include <HighShelfFilter/HighShelfFilter.h>
#include <array>
namespace synthyboy::dsp {
inline std::optional<std::array<BiquadCoefficients,2>> tiltShelf(double fs,double f,double q,double g) noexcept {auto l=lowShelf(fs,f,q,-g*.5),h=highShelf(fs,f,q,g*.5);if(!l||!h||!std::isfinite(g))return {};return std::array<BiquadCoefficients,2>{*l,*h};}
}

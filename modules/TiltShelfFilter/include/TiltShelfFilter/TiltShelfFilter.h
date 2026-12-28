#pragma once
#include <HighShelfFilter/HighShelfFilter.h>
namespace synthyboy::dsp {
// One high shelf lowered by half its gain: -g/2 below, +g/2 above and 0 dB at the corner. A resonance counts once.
inline std::optional<BiquadCoefficients> tiltShelf(double fs,double f,double q,double g) noexcept {
 auto c=highShelf(fs,f,q,g);if(!c)return {};
 const double level=std::pow(10.0,-g/40);c->b0*=level;c->b1*=level;c->b2*=level;
 return c->valid()?c:std::nullopt;
}
}

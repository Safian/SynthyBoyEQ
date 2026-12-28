#pragma once
#include <Biquad/ShelfDesign.h>
namespace synthyboy::dsp {
// The opposite high shelf, raised by the full gain.
inline std::optional<BiquadCoefficients> lowShelf(double fs,double f,double q,double g) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0||!std::isfinite(g)) return {};
 auto c=matched::highShelf(fs,f,q,-g);if(!c)return {};
 const double level=std::pow(10.0,g/20);c->b0*=level;c->b1*=level;c->b2*=level;
 return c->valid()?c:std::nullopt;
}
}

#pragma once
#include <StereoProcessing/StereoProcessing.h>
#include <algorithm>
#include <cmath>
namespace synthyboy::dsp {
struct GoniometerPoint {float x=0,y=0;};
// Position of one sample pair, x to the right and y upwards: left leans to the upper left, right to the upper right, mono is
// vertical and antiphase horizontal. An invalid pair lies in the centre.
inline GoniometerPoint goniometerPoint(float left,float right) noexcept {
 if(!std::isfinite(left)||!std::isfinite(right))return {};
 const auto ms=midSide(left,right);return {float(-ms.side),float(ms.mid)};
}
}

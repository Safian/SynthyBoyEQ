#pragma once
#include <FractionalSlope/FractionalSlope.h>
#include <FlatTiltFilter/ParameterContract.h>
namespace synthyboy::dsp {
inline std::optional<SectionDesign<powerLawSections>> flatTilt(double fs,double pivot,double slopeDbPerOct) noexcept {
 if(!std::isfinite(slopeDbPerOct)||slopeDbPerOct<tilt_parameters::min||slopeDbPerOct>tilt_parameters::max)return {};
 return powerLaw(fs,tilt_parameters::lowHz,fs*tilt_parameters::highFraction,pivot,slopeDbPerOct/(20*std::log10(2.)));
}
}

#pragma once
#include <FractionalSlope/FractionalSlope.h>
#include <FlatTiltFilter/ParameterContract.h>
namespace synthyboy::dsp {
inline std::optional<SectionDesign<powerLawPairs>> flatTilt(double fs,double pivot,double slopeDbPerOct) noexcept {
 if(!std::isfinite(slopeDbPerOct)||slopeDbPerOct<tilt_parameters::min||slopeDbPerOct>tilt_parameters::max)return {};
 const double high=std::min(tilt_parameters::highHz,fs*tilt_parameters::highFraction);
 return powerLaw(fs,tilt_parameters::lowHz,high,pivot,slopeDbPerOct/(20*std::log10(2.)));
}
}

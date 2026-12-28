#pragma once
#include <Biquad/AnalogPrototype.h>
#include <Biquad/MatchedDesign.h>
namespace synthyboy::dsp {
// Exact zero at the centre and 0 dB at 0 Hz. The numerator is fixed by the zero, so the denominator is fitted to the
// analog magnitude instead; that keeps the width of the notch close to Nyquist.
inline std::optional<BiquadCoefficients> notch(double fs,double f,double q) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0)return {};
 // Right below Nyquist the fit has no room above the centre. There the denominator of the highest usable centre serves.
 const double zero=2*pi*f/fs;f=std::min(f,.495*fs);
 const double w=2*pi*f/fs,centre=matched::position(fs,f);
 const auto points=matched::fitPoints<1>(fs,f/8,{f},q);
 auto p=points,target=points;
 for(std::size_t i=0;i<points.size();++i){
  const double r=points[i]/f,d=p[i]=matched::position(fs,points[i]);
  // |numerator|^2 over the analog magnitude, with its limit at the centre.
  target[i]=std::abs(r-1)<1e-6?std::pow(w*std::sin(w)/q,2):16*(d-centre)*(d-centre)/analog::notch(r,q);
 }
 const auto a=matched::factor(matched::fit(16*centre*centre,p,target));if(!a)return {};
 const double level=std::pow(std::sin(w/2)/std::sin(zero/2),2);   // 0 dB at 0 Hz
 return normalize(level,-2*level*std::cos(zero),level,(*a)[0],(*a)[1],(*a)[2]);
}
}

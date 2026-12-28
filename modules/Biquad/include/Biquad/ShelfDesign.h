#pragma once
#include <Biquad/AnalogPrototype.h>
#include <Biquad/MatchedDesign.h>
namespace synthyboy::dsp::matched {
// High shelf with any Q. No closed form is published for that, so the numerator is fitted to the analog magnitude. The cut
// is designed, because its poles lie below the corner; the boost is its inverse, so both cancel.
inline std::optional<BiquadCoefficients> highShelf(double fs,double f,double q,double gain) noexcept {
 const double cut=-std::abs(gain),a=std::pow(10.,cut/40),pole=f*std::sqrt(a),zero=f/std::sqrt(a);
 const auto poles=impulseInvariant(2*pi*pole/fs,1/(2*q));
 if(gain==0)return flat(poles);
 const auto points=fitPoints<2>(fs,f/8,{pole,zero},q);
 auto p=points,target=points;
 for(std::size_t i=0;i<points.size();++i){p[i]=position(fs,points[i]);target[i]=analog::highShelf(points[i]/f,q,cut)*poles.square.at(p[i]);}
 const auto c=section(fit(poles.square.c0,p,target),poles);
 if(!c)return {};
 const auto boost=inverse(*c);if(!boost)return {};
 return gain<0?c:boost;
}
}

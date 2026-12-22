#pragma once
#include <cmath>
#include <optional>
namespace synthyboy::dsp {
// Coefficients computed once on the control owner for the actual update rate.
inline std::optional<double> exponentialMeanCoefficient(double rate,double timeMs)noexcept{
 if(!std::isfinite(rate)||rate<=0||!std::isfinite(timeMs)||timeMs<0)return {};
 return timeMs==0?0.:std::exp(-1000./(rate*timeMs));
}
inline double exponentialMean(double previous,double sample,double alpha)noexcept{return alpha*previous+(1-alpha)*sample;}
// Signed log-level reference. Caller owns domain, silence floor and gain law.
// A reference starts at its first non-silent value and holds below the floor.
class LevelReference {
 double value_=0;bool valid_=false;
public:
 void reset()noexcept{value_=0;valid_=false;}
 std::optional<double> update(double level,double alpha,double silenceFloor)noexcept{
  if(std::isfinite(level)&&level>=silenceFloor){value_=valid_?exponentialMean(value_,level,alpha):level;valid_=true;}
  return valid_?std::optional<double>{value_}:std::nullopt;
 }
};
}

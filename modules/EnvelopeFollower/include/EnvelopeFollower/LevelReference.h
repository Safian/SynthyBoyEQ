#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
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
// Running program level in dB for one detector. Counts are in updates.
struct ProgramReferenceTiming {double alpha=0,floorDb=0,gateDb=0;std::uint32_t settle=0,hold=0;};
// It waits until the detector has settled, then averages all levels so far and turns into the exponential mean. Silence
// and levels further than the gate below the reference are pauses and leave it alone, unless they last longer than the hold.
class ProgramReference {
 double value_=0;std::uint32_t settled_=0,count_=0,quiet_=0;
public:
 void reset()noexcept{*this=ProgramReference{};}
 std::optional<double> update(double level,const ProgramReferenceTiming& t)noexcept{
  const bool audible=std::isfinite(level)&&level>=t.floorDb;
  if(!count_){
   if(!audible){settled_=0;return {};}
   if(settled_<t.settle){++settled_;return {};}
   value_=level;count_=1;return value_;
  }
  if(!audible)return value_;
  if(level<value_-t.gateDb){if(quiet_<t.hold){++quiet_;return value_;}}
  else quiet_=0;
  if(count_!=UINT32_MAX)++count_;
  value_+=(level-value_)*std::max(1./count_,1-t.alpha);
  return value_;
 }
};
}

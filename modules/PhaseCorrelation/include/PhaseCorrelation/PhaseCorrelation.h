#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
namespace synthyboy::dsp {
inline std::optional<double> phaseCorrelation(const float* l,const float* r,std::size_t n) noexcept {if(!l||!r||!n)return {};double ll=0,rr=0,lr=0;for(std::size_t i=0;i<n;++i){double a=l[i],b=r[i];if(!std::isfinite(a)||!std::isfinite(b))return {};ll+=a*a;rr+=b*b;lr+=a*b;}if(ll==0||rr==0)return {};return std::clamp(lr/(std::sqrt(ll)*std::sqrt(rr)),-1.,1.);}
// Correlation and side share of a running signal: the energies are averaged, then divided. Consecutive blocks of any size.
class CorrelationMeter {
 double ll_=0,rr_=0,lr_=0,quiet_=0;
public:
 static constexpr double averageSeconds=.3,clearSeconds=1,floorPower=1e-10;   // -100 dBFS: below it there is no signal to compare
 bool valid()const noexcept{return ll_+rr_>floorPower;}
 // 0 while one channel is silent: nothing is shared.
 double correlation()const noexcept{return valid()&&ll_>1e-20&&rr_>1e-20?std::clamp(lr_/std::sqrt(ll_*rr_),-1.,1.):0;}
 // Side energy over the sum of mid and side energy.
 double sideFraction()const noexcept{return valid()?std::clamp((ll_+rr_-2*lr_)/(2*(ll_+rr_)),0.,1.):0;}
 void reset()noexcept{*this={};}
 bool push(const float* l,const float* r,std::size_t n,double fs)noexcept{
  if(!l||!r||!n||!std::isfinite(fs)||fs<=0)return false;
  double ll=0,rr=0,lr=0;for(std::size_t i=0;i<n;++i){const double a=l[i],b=r[i];if(!std::isfinite(a)||!std::isfinite(b))return false;ll+=a*a;rr+=b*b;lr+=a*b;}
  const double seconds=double(n)/fs;
  // After the signal has ended the reading is cleared; the average alone would carry the last one on for many seconds.
  quiet_=(ll+rr)/double(n)>floorPower?0:quiet_+seconds;
  if(quiet_>clearSeconds){ll_=rr_=lr_=0;return true;}
  const double a=-std::expm1(-seconds/averageSeconds);
  ll_+=(ll/double(n)-ll_)*a;rr_+=(rr/double(n)-rr_)*a;lr_+=(lr/double(n)-lr_)*a;return true;
 }
};
}

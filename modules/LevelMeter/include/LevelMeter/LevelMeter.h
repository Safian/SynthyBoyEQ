#pragma once
#include <cmath>
#include <cstddef>
#include <algorithm>
namespace synthyboy::dsp {
struct LevelReading {double peak=0,rms=0;bool clip=false,valid=false;};
inline LevelReading measureLevel(const float* x,std::size_t n) noexcept {LevelReading v;if(!x||!n)return v;double e=0;for(std::size_t i=0;i<n;++i){double a=x[i];if(!std::isfinite(a))return {};v.peak=std::max(v.peak,std::abs(a));e+=a*a;}v.rms=std::sqrt(e/n);v.clip=v.peak>=1;v.valid=true;return v;}
// Display ballistics of an amplitude: a rise shows at once, stays for the hold time, then falls at a constant rate in dB.
class PeakBallistics {
 double value_=0,age_=0;
public:
 static constexpr double fallDbPerSecond=15;
 double value()const noexcept{return value_;}
 void reset()noexcept{*this={};}
 double update(double x,double seconds,double holdSeconds)noexcept{
  if(x>=value_){value_=x;age_=0;return value_;}
  const double falling=std::min(seconds,std::max(0.,age_+seconds-holdSeconds));
  age_+=seconds;value_=std::max(x,value_*std::pow(10.,-fallDbPerSecond*falling/20));return value_;
 }
};
// One channel of a level display, fed with consecutive blocks of any size. All values are amplitudes.
class LevelMeter {
 double meanSquare_=0,maximum_=0;bool clip_=false;PeakBallistics peak_,held_;
public:
 static constexpr double averageSeconds=.3,holdSeconds=1.5;
 double rms()const noexcept{return std::sqrt(meanSquare_);}
 double peak()const noexcept{return peak_.value();}
 double held()const noexcept{return held_.value();}
 double maximum()const noexcept{return maximum_;}   // the highest peak since clearMaximum
 bool clipped()const noexcept{return clip_;}        // latched until clearMaximum
 void clearMaximum()noexcept{maximum_=0;clip_=false;held_.reset();}
 // A block with an invalid sample changes nothing.
 bool push(const float* x,std::size_t n,double fs)noexcept{
  const auto v=measureLevel(x,n);if(!v.valid||!std::isfinite(fs)||fs<=0)return false;
  const double seconds=double(n)/fs;
  meanSquare_+=(v.rms*v.rms-meanSquare_)*-std::expm1(-seconds/averageSeconds);
  peak_.update(v.peak,seconds,0);held_.update(v.peak,seconds,holdSeconds);
  maximum_=std::max(maximum_,v.peak);clip_=clip_||v.clip;return true;
 }
};
}

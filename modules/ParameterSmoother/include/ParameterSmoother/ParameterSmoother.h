#pragma once
#include <cmath>
#include <cstddef>
namespace synthyboy::dsp {
// The share of the new path in a crossfade, t from 0 to 1. Slope and curvature are zero at both ends: the corners of a straight fade are
// heard as clicks on low tones. fadeShape(t)+fadeShape(1-t)=1, so equal paths add up to themselves.
constexpr double fadeShape(double t) noexcept {return t*t*t*(10+t*(6*t-15));}
// Moves along fadeShape and lands exactly on the target. A target that arrives on the way waits for the end of the move, the newest one wins:
// turning round in the middle would put the corner back.
class ParameterSmoother {
 double start_=0,current_=0,target_=0,waiting_=0;std::size_t done_=0,length_=0,waitingLength_=0;
public:
 void reset(double x) noexcept {start_=current_=target_=std::isfinite(x)?x:0;done_=length_=waitingLength_=0;}
 // Lands at once on the newest target.
 void finish() noexcept {reset(waitingLength_?waiting_:target_);}
 bool setTarget(double x,std::size_t samples) noexcept {
  if(!std::isfinite(x)||!std::isfinite(x-target_)||!std::isfinite(x-current_))return false;
  if(!samples){reset(x);return true;}
  waitingLength_=0;if(x==target_)return true;
  if(length_){waiting_=x;waitingLength_=samples;}else begin(x,samples);
  return true;
 }
 double next() noexcept {
  if(!length_)return current_;
  if(++done_<length_)return current_=start_+(target_-start_)*fadeShape(static_cast<double>(done_)/static_cast<double>(length_));
  current_=target_;length_=0;if(waitingLength_)begin(waiting_,waitingLength_);
  return current_;
 }
private:
 void begin(double x,std::size_t samples) noexcept {start_=current_;target_=x;length_=samples;done_=waitingLength_=0;}
};
}

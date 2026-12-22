#pragma once
#include <cmath>
#include <cstddef>
namespace synthyboy::dsp {
class ParameterSmoother {double current_=0,target_=0,step_=0;std::size_t remaining_=0;
public:
 void reset(double x) noexcept {current_=target_=std::isfinite(x)?x:0;step_=0;remaining_=0;}
 bool setTarget(double x,std::size_t samples) noexcept {if(!std::isfinite(x))return false;if(!samples){reset(x);return true;}double step=(x-current_)/static_cast<double>(samples);if(!std::isfinite(step))return false;target_=x;step_=step;remaining_=samples;return true;}
 double next() noexcept {if(remaining_&&!--remaining_)current_=target_;else if(remaining_)current_+=step_;return current_;}
};
}

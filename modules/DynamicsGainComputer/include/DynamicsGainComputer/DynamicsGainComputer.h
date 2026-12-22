#pragma once
#include <cmath>
#include <algorithm>
#include <optional>
#include <DynamicsGainComputer/ParameterContract.h>
namespace synthyboy::dsp {
enum class DynamicsMode {CompressAbove,ExpandBelow};
inline std::optional<double> dynamicGainDb(double level,double threshold,double ratio,double knee,double maxReduction,DynamicsMode mode) noexcept {
 if(!std::isfinite(level)||!std::isfinite(threshold)||!std::isfinite(ratio)||!std::isfinite(knee)||!std::isfinite(maxReduction)||ratio<1||knee<0||maxReduction<0)return {};
 double x=mode==DynamicsMode::CompressAbove?level-threshold:threshold-level;
 double slope=mode==DynamicsMode::CompressAbove?1.-1./ratio:ratio-1.;
 if(mode!=DynamicsMode::CompressAbove&&mode!=DynamicsMode::ExpandBelow)return {};
 double over=0;if(knee==0)over=std::max(0.,x);else if(x>=knee*.5)over=x;else if(x> -knee*.5){double t=x+knee*.5;over=t*t/(2*knee);}
 if(slope==0)return 0.;
 return -std::min(maxReduction,slope*over);
}
// The magnitude law is unchanged; signed range chooses EQ boost or cut.
inline std::optional<double> signedDynamicGainDb(double level,double threshold,double ratio,double knee,double range,DynamicsMode mode) noexcept {
 if(!std::isfinite(range))return {};
 auto reduction=dynamicGainDb(level,threshold,ratio,knee,std::abs(range),mode);
 if(!reduction)return {};
 return std::copysign(std::abs(*reduction),range);
}
}

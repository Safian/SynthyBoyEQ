#pragma once
#include <CurveRenderer/CurveRenderer.h>
namespace synthyboy::mpcui {
// Display-only interpolation of an already calibrated analyzer dB grid.
// No FFT, smoothing or collision math here. The worker supplies display dB,
// including the selected hold/tilt settings; the curve is sampled in log Hz.
template<class SceneBuilder>
bool emitSpectrum(SceneBuilder& scene,const double* db,std::size_t bins,double fs,double lowHz,double highHz,PlotRect rect,PlotRange range,CurveStyle style,std::size_t points,float* scratch,std::size_t scratchCount,std::size_t backendLimit)noexcept {
 if(!db||bins<2||!std::isfinite(fs)||fs<=0||!std::isfinite(lowHz)||!std::isfinite(highHz)||lowHz<=0||highHz<=lowHz||highHz>fs*.5||points<2)return false;
 for(std::size_t i=0;i<bins;++i)if(!std::isfinite(db[i]))return false;
 const double lo=std::log(lowHz),hi=std::log(highHz);
 return emitCurve(scene,rect,range,style,points,scratch,scratchCount,backendLimit,[&](std::size_t i){
  const double f=i==0?lowHz:i==points-1?highHz:std::exp(lo+(hi-lo)*static_cast<double>(i)/(points-1));
  const double idx=std::clamp(f/(fs*.5)*static_cast<double>(bins-1),0.,static_cast<double>(bins-1));const auto a=static_cast<std::size_t>(idx),b=std::min(a+1,bins-1);return db[a]+(db[b]-db[a])*(idx-a);
 });
}
}

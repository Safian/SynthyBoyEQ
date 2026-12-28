#pragma once
#include <CurveRenderer/CurveRenderer.h>
#include <SpectrumAnalyzer/LogPoints.h>
namespace synthyboy::mpcui {
// Draws an already calibrated analyzer dB grid over log frequency. Each point shows the highest of its bins (LogPoints).
// No FFT, smoothing or collision math here. The worker supplies display dB,
// including the selected hold/tilt settings.
template<class SceneBuilder>
bool emitSpectrum(SceneBuilder& scene,const double* db,std::size_t bins,double fs,double lowHz,double highHz,PlotRect rect,PlotRange range,CurveStyle style,std::size_t points,float* scratch,std::size_t scratchCount,std::size_t backendLimit)noexcept {
 if(!db||!dsp::LogPoints::valid(bins,fs,lowHz,highHz,points))return false;
 for(std::size_t i=0;i<bins;++i)if(!std::isfinite(db[i]))return false;
 const dsp::LogPoints axis(bins,fs,lowHz,highHz,points);
 return emitCurve(scene,rect,range,style,points,scratch,scratchCount,backendLimit,[&](std::size_t i){return axis.peak(i,[&](std::size_t k){return db[k];});});
}
}

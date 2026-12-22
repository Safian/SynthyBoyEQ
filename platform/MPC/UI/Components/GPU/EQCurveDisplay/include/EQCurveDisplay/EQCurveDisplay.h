#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <CurveRenderer/CurveRenderer.h>
#include <cstddef>
#include <cmath>
#include <algorithm>
namespace synthyboy::mpcui {
struct CurveSample {double frequencyHz,leftDb,rightDb;};
// Read a stopped EQ or immutable copy on the UI worker. Data only; existing GPU renderer owns drawing.
inline bool sampleEQCurve(const dsp::ParametricEQ& eq,double low,double high,CurveSample* out,std::size_t n) noexcept {if(!out||n<2||!std::isfinite(low)||!std::isfinite(high)||low<=0||high<=low||high>eq.sampleRate()*.5)return false;const double lo=std::log(low),hi=std::log(high);for(std::size_t i=0;i<n;++i){double f=i==0?low:i==n-1?high:std::exp(lo+(hi-lo)*static_cast<double>(i)/(n-1));auto h=eq.response(f);auto db=[](double a){return 20*std::log10(std::max(a,1e-15));};out[i]={f,db(std::abs(h.ll)),db(std::abs(h.rr))};}return true;}
// Renderer-facing data adapter; channel selection is the displayed diagonal
// transfer component, not a full mixed-placement response decomposition.
template<class SceneBuilder>
bool emitEQCurve(SceneBuilder& scene,const CurveSample* samples,std::size_t n,bool right,PlotRect rect,PlotRange range,CurveStyle style,float* scratch,std::size_t scratchCount,std::size_t backendLimit)noexcept {
 if(!samples)return false;
 return emitCurve(scene,rect,range,style,n,scratch,scratchCount,backendLimit,[&](std::size_t i){return right?samples[i].rightDb:samples[i].leftDb;});
}
}

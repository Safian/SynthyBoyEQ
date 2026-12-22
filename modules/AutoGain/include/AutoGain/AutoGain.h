#pragma once
#include <LoudnessMeter/LoudnessMeter.h>
#include <ParametricEQ/ParametricEQ.h>
#include <AutoGain/ParameterContract.h>
namespace synthyboy::dsp {
inline double clampCompensation(double db)noexcept{return std::clamp(db,autogain_parameters::compensationMin,autogain_parameters::compensationMax);}
// Caller supplies a stopped/control-owned EQ model. Equal uncorrelated stereo power per log-frequency interval.
inline std::optional<double> estimatedAutoGain(const ParametricEQ& eq,double fs,double low=20,double high=20000,std::size_t points=512) noexcept {
 if(!std::isfinite(fs)||fs<=0||!std::isfinite(low)||!std::isfinite(high)||low<=0||high<=low||points<2||points>8192)return {};
 high=std::min(high,fs*.49);if(high<=low)return {};
 const double lo=std::log(low),step=(std::log(high)-lo)/points;double power=0;
 for(std::size_t i=0;i<points;++i){auto h=eq.response(std::exp(lo+(i+.5)*step));power+=(std::norm(h.ll)+std::norm(h.lr)+std::norm(h.rl)+std::norm(h.rr))*.5;}
 if(!std::isfinite(power)||power<=0)return {};
 return clampCompensation(-10*std::log10(power/points));
}
class AutoGainCapture {
 LoudnessMeter before_,after_;
public:
 explicit AutoGainCapture(double fs,std::size_t maxBlocks=6000):before_(fs,maxBlocks),after_(fs,maxBlocks){}
 void reset()noexcept{before_.reset();after_.reset();}
 bool process(float inL,float inR,float outL,float outR)noexcept{bool a=before_.process(inL,inR),b=after_.process(outL,outR);return a&&b;}
 std::optional<double> compensationDb()const noexcept{auto a=before_.integrated(),b=after_.integrated();if(!a||!b||before_.blocks()!=after_.blocks())return {};return clampCompensation(*a-*b);}
};
}

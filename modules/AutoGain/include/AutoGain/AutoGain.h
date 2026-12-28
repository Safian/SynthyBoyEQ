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
// Loudness before minus loudness after, over the same gate blocks: the input decides the gate for both, so a cut that pushes a passage
// under the gate does not remove it from the output side only. Fixed size, any capture length.
class AutoGainCapture {
 LoudnessMeter before_,after_;GatedBlocks pairs_;
public:
 explicit AutoGainCapture(double fs):before_(fs),after_(fs){}
 void reset()noexcept{before_.reset();after_.reset();pairs_.reset();}
 bool process(float inL,float inR,float outL,float outR)noexcept{
  const bool a=before_.process(inL,inR),b=after_.process(outL,outR);
  if(a&&b&&before_.newBlock())pairs_.add(before_.blockEnergy(),after_.blockEnergy());
  return a&&b;
 }
 std::optional<double> compensationDb()const noexcept{
  if(!before_.validCapture()||!after_.validCapture())return {};
  const auto m=pairs_.means();if(!m||!((*m)[1]>0))return {};
  return clampCompensation(10*std::log10((*m)[0]/(*m)[1]));
 }
};
}

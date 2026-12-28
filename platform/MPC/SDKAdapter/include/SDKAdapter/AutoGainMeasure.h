#pragma once
// Measured auto gain: the loudness directly before and directly after the filters over a capture (LoudnessMeter blocks, one gate for both),
// compared by the AutoGain module. The analyzer packets carry the output tap later by filterLatency samples; the input tap is delayed by the
// same amount. Bypass, balance, width, output gain, limiter and the old compensation are behind the taps, so the result is the
// compensation itself. Control thread only.
#include <AutoGain/AutoGain.h>
#include <EQEngine/AnalyzerTap.h>
#include <optional>
#include <vector>
namespace synthyboy::mpc {
class AutoGainMeasure {
 dsp::AutoGainCapture capture_;std::vector<float> delayL_,delayR_;std::size_t pos_=0;bool active_=false;
public:
 explicit AutoGainMeasure(double fs):capture_(fs){}
 void start(){capture_.reset();delayL_.clear();delayR_.clear();pos_=0;active_=true;}
 void stop()noexcept{active_=false;}
 bool active()const noexcept{return active_;}
 void consume(const plugin::AnalyzerPacket& p){
  if(!active_)return;
  if(delayL_.size()!=p.filterLatency){delayL_.assign(p.filterLatency,0.f);delayR_.assign(p.filterLatency,0.f);pos_=0;}
  for(std::size_t i=0;i<plugin::AnalyzerPacket::frames;++i){
   float l=p.filterInL[i],r=p.filterInR[i];
   if(!delayL_.empty()){std::swap(l,delayL_[pos_]);std::swap(r,delayR_[pos_]);pos_=(pos_+1)%delayL_.size();}
   capture_.process(l,r,p.filterOutL[i],p.filterOutR[i]);
  }
 }
 std::optional<double> compensationDb()const noexcept{return capture_.compensationDb();}
};
}

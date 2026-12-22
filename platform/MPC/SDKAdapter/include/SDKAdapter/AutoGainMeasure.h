#pragma once
// Measured auto gain: integrated loudness (LoudnessMeter, BS.1770 gating) of the EQ input and output over a capture, compared by the AutoGain
// module. The analyzer packets carry the post-signal delayed by the engine latency; the pre-signal is delayed by the same amount before it is
// compared. The result is the loudness the output stage must give back (pre minus post); the caller adds the output gain and the
// compensation that were active during the capture. Control thread only.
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
  if(!active_||!p.latencyKnown)return;
  if(delayL_.size()!=p.latencySamples){delayL_.assign(p.latencySamples,0.f);delayR_.assign(p.latencySamples,0.f);pos_=0;}
  for(std::size_t i=0;i<plugin::AnalyzerPacket::frames;++i){
   float l=p.preL[i],r=p.preR[i];
   if(!delayL_.empty()){std::swap(l,delayL_[pos_]);std::swap(r,delayR_[pos_]);pos_=(pos_+1)%delayL_.size();}
   capture_.process(l,r,p.postL[i],p.postR[i]);
  }
 }
 std::optional<double> compensationDb()const noexcept{return capture_.compensationDb();}
};
}

#pragma once
#include <DynamicEQ/DynamicEQ.h>
#include <tuple>
namespace synthyboy::dsp {
// Value comparison for keeping detector/filter histories on unchanged slots.
inline bool sameDynamicConfig(const DynamicConfig& a,const DynamicConfig& b)noexcept {
 auto fields=[](const DynamicConfig& c){return std::tie(c.type,c.placement,c.frequency,c.q,c.staticGainDb,c.rangeDb,c.thresholdDb,c.ratio,c.kneeDb,c.attackMs,c.releaseMs,c.highPassHz,c.lowPassHz,c.mode,c.detector,c.source,c.trigger,c.enabled,c.autoThreshold,c.autoTiming);};
 return fields(a)==fields(b);
}
// Coefficients are prepared by the control owner. The running level, gain and filter
// histories are taken over on the audio owner. No dynamic allocation or coefficient design in apply/process. Runtime states never
// travel back from the audio owner to the control owner.
class DynamicTransition {
 DynamicEQ current_{},old_{};
 std::size_t remaining_=0,total_=0;std::array<double,2> listen_{};
public:
 bool configure(double fs,const DynamicConfig& c)noexcept{DynamicEQ next;if(!next.configure(fs,c))return false;current_=next;old_={};remaining_=total_=0;listen_={};return true;}
 bool transitioning()const noexcept{return remaining_!=0;}
 std::size_t transitionRemaining()const noexcept{return remaining_;}
 bool enabled()const noexcept{return current_.enabled()||(transitioning()&&old_.enabled());}
 bool applyPrepared(const DynamicEQ& next,std::size_t fade)noexcept{
  if(transitioning())return false;
  if(sameDynamicConfig(current_.config(),next.config()))return true;
  old_=current_;current_=next;current_.adoptState(old_);remaining_=total_=(old_.enabled()||current_.enabled())?fade:0;
  // A zero-length swap must not expose the previous detector before the next sample.
  if(!remaining_)listen_=current_.listenStereo();
  return true;
 }
 void reset()noexcept{current_.reset();old_={};remaining_=total_=0;listen_={};}
 void process(double& l,double& r,double il,double ir,const double* el=nullptr,const double* er=nullptr)noexcept{
  if(remaining_<=1){remaining_=0;current_.process(l,r,il,ir,el,er);listen_=current_.listenStereo();return;}
  double oldL=l,oldR=r;old_.process(oldL,oldR,il,ir,el,er);current_.process(l,r,il,ir,el,er);
  const double mix=static_cast<double>(total_-remaining_+1)/static_cast<double>(total_);l=oldL+(l-oldL)*mix;r=oldR+(r-oldR)*mix;const auto a=old_.listenStereo(),b=current_.listenStereo();listen_={a[0]+(b[0]-a[0])*mix,a[1]+(b[1]-a[1])*mix};--remaining_;
 }
 // New path snapshot; during a fade it describes the target path, not the mixed signal.
 std::array<double,2> listenStereo()const noexcept{return enabled()?listen_:std::array<double,2>{};}
 DynamicTelemetry snapshot()const noexcept{return current_.snapshot();}
};
}

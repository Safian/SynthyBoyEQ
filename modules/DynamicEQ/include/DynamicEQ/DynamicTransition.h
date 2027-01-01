#pragma once
#include <DynamicEQ/DynamicEQ.h>
#include <tuple>
namespace synthyboy::dsp {
// Value comparison for keeping detector/filter histories on unchanged slots.
inline bool sameDynamicConfig(const DynamicConfig& a,const DynamicConfig& b)noexcept {
 auto fields=[](const DynamicConfig& c){return std::tie(c.type,c.placement,c.frequency,c.q,c.staticGainDb,c.slope,c.stereoLink,c.rangeDb,c.thresholdDb,c.ratio,c.kneeDb,c.attackMs,c.releaseMs,c.highPassHz,c.lowPassHz,c.mode,c.detector,c.source,c.trigger,c.enabled,c.autoThreshold,c.autoTiming);};
 return fields(a)==fields(b);
}
// Coefficients are prepared by the control owner. The running level, gain and filter
// histories are taken over on the audio owner. No dynamic allocation or coefficient design in apply/process. Runtime states never
// travel back from the audio owner to the control owner.
class DynamicTransition {
 DynamicEQ current_{},old_{};
 static constexpr std::size_t maxBlock=DynamicEQ::maxBlock;
 std::size_t remaining_=0,total_=0;std::array<double,2> listen_{};
public:
 bool configure(double fs,const DynamicConfig& c)noexcept{DynamicEQ next;if(!next.configure(fs,c))return false;current_=next;old_={};remaining_=total_=0;listen_={};return true;}
 bool transitioning()const noexcept{return remaining_!=0;}
 std::size_t transitionRemaining()const noexcept{return remaining_;}
 bool enabled()const noexcept{return current_.enabled()||(transitioning()&&old_.enabled());}
 bool applyPrepared(const DynamicEQ& next,std::size_t fade)noexcept{
  if(transitioning())return false;
  if(sameDynamicConfig(current_.config(),next.config()))return true;
  old_=current_;current_=next;current_.setWhole(old_.whole());current_.adoptState(old_);remaining_=total_=(old_.enabled()||current_.enabled())?fade:0;
  // A zero-length swap must not expose the previous detector before the next sample.
  if(!remaining_)listen_=current_.listenStereo();
  return true;
 }
 void reset()noexcept{current_.reset();old_={};remaining_=total_=0;listen_={};}
 // The band and its moving gain in one piece (DynamicEQ::whole). The old path keeps its form until the fade is over.
 bool whole()const noexcept{return current_.whole();}
 // Audio owner: changes the form over `fade` samples, or within the running fade.
 void setWhole(bool whole,std::size_t fade)noexcept{
  if(whole==current_.whole())return;
  if(!remaining_&&fade){old_=current_;remaining_=total_=fade;}
  current_.setWhole(whole);
 }
 // Lets the new path of the running fade settle for `samples` before it is heard.
 void wait(std::size_t samples)noexcept{if(remaining_)remaining_+=samples;}
 BandStates history()const noexcept{return current_.history();}
 void resume(const BandStates& h)noexcept{current_.resume(h);}
 const DynamicConfig& config()const noexcept{return current_.config();}
 void process(double& l,double& r,double il,double ir,const double* el=nullptr,const double* er=nullptr)noexcept{process(&l,&r,&il,&ir,el,er,1,[](bool,double*,double*,std::size_t){});}
 // A block with the static filter of the band: band(previous,l,r,n) runs it in place, as it was before the running edit or as it
 // is. It is called for the paths that do not contain it.
 template<class Band> void process(double* l,double* r,const double* il,const double* ir,const double* el,const double* er,std::size_t n,Band&& band)noexcept{
  while(n){
   const bool fading=remaining_>1;
   const std::size_t m=std::min({n,maxBlock,fading?remaining_-1:n});
   if(!fading){
    remaining_=0;if(!current_.whole())band(false,l,r,m);
    current_.process(l,r,il,ir,el,er,m);listen_=current_.listenStereo();
   }else{
    // Two paths that both need the static filter share it, with its own edit.
    const bool apart=old_.whole()!=current_.whole();std::array<double,maxBlock> oldL,oldR;
    if(!apart&&!current_.whole())band(false,l,r,m);
    std::copy_n(l,m,oldL.begin());std::copy_n(r,m,oldR.begin());
    if(apart){if(current_.whole())band(true,oldL.data(),oldR.data(),m);else band(false,l,r,m);}
    old_.process(oldL.data(),oldR.data(),il,ir,el,er,m);current_.process(l,r,il,ir,el,er,m);
    double mix=0;
    for(std::size_t i=0;i<m;++i,--remaining_){mix=remaining_>total_?0.:fadeShape(static_cast<double>(total_-remaining_+1)/static_cast<double>(total_));l[i]=oldL[i]+(l[i]-oldL[i])*mix;r[i]=oldR[i]+(r[i]-oldR[i])*mix;}
    const auto a=old_.listenStereo(),b=current_.listenStereo();listen_={a[0]+(b[0]-a[0])*mix,a[1]+(b[1]-a[1])*mix};
   }
   l+=m;r+=m;il+=m;ir+=m;if(el)el+=m;if(er)er+=m;n-=m;
  }
 }
 // New path snapshot; during a fade it describes the target path, not the mixed signal.
 std::array<double,2> listenStereo()const noexcept{return enabled()?listen_:std::array<double,2>{};}
 DynamicTelemetry snapshot()const noexcept{return current_.snapshot();}
};
}

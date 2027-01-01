#pragma once
#include <array>
#include <ParametricEQ/ParameterContract.h>
#include <cstddef>
#include <cstdint>
#include <ParameterSmoother/ParameterSmoother.h>
#include <StereoProcessing/StereoProcessing.h>
#include <TiltShelfFilter/TiltShelfFilter.h>
#include <Biquad/AnalogPrototype.h>
#include <BellFilter/BellFilter.h>
#include <LowShelfFilter/LowShelfFilter.h>
#include <HighShelfFilter/HighShelfFilter.h>
#include <LowCutFilter/LowCutFilter.h>
#include <HighCutFilter/HighCutFilter.h>
#include <NotchFilter/NotchFilter.h>
#include <BandPassFilter/BandPassFilter.h>
#include <AllPassFilter/AllPassFilter.h>
#include <FractionalSlope/FractionalSlope.h>
#include <FlatTiltFilter/FlatTiltFilter.h>
#include <Biquad/StateVariable.h>
namespace synthyboy::dsp {
// Append types; do not reorder the provisional internal enum values.
enum class FilterType {Bell,LowShelf,HighShelf,LowCut,HighCut,Notch,BandPass,AllPass,TiltShelf,FlatTilt};
struct BandConfig {FilterType type=FilterType::Bell;Placement placement=Placement::Stereo;double frequency=eq_parameters::frequencyDefault,gain=eq_parameters::gainDefault,q=eq_parameters::qDefault;bool enabled=true;double cutSlope=0;double tiltSlope=tilt_parameters::defaultSlope;bool brickwall=false;std::uint32_t id=0;};  // id: persistent band identity, 0 = unassigned; see PresetsAutomation assignBandIds. Never read by the DSP.
// Shared control/audio-independent split contract: preserves cascade order by using
// the next empty slot. Coefficients and target eligibility are validated by the owner.
inline std::optional<std::array<BandConfig,2>> splitStereoBand(const BandConfig& b,bool midSide) noexcept {
 if(b.placement!=Placement::Stereo)return {};
 auto first=b,second=b;first.placement=midSide?Placement::Mid:Placement::Left;second.placement=midSide?Placement::Side:Placement::Right;
 return std::array<BandConfig,2>{first,second};
}
// Slope applies to Bell, Shelves, Cuts and BandPass; Brickwall applies to LowCut/HighCut only.
inline constexpr bool supportsSlope(FilterType t) noexcept {
 return t==FilterType::Bell||t==FilterType::LowShelf||t==FilterType::HighShelf||t==FilterType::LowCut||t==FilterType::HighCut||t==FilterType::BandPass||t==FilterType::TiltShelf;
}
// The nearest slope that filter sections have: steps of 12 dB/oct for Bell and Band Pass, of 6 dB/oct for the others. 0 stays:
// it is the plain two-pole design. Any other slope exists only as a linear-phase magnitude target.
inline double sectionSlope(FilterType t,double slope) noexcept {
 if(!(slope>0)||!supportsSlope(t))return slope;
 const double step=t==FilterType::Bell||t==FilterType::BandPass?2*cut_parameters::step:cut_parameters::step;
 return std::clamp(std::floor(slope/step+.5)*step,step,double(cut_parameters::maxSlope));
}
// Q shapes every band except Flat Tilt, a Brickwall cut, and one-pole 6 dB/oct cuts/shelves, which have no resonance.
inline bool usesQ(const BandConfig& b) noexcept {
 if(b.type==FilterType::LowCut||b.type==FilterType::HighCut)return !b.brickwall&&(b.cutSlope==0||b.cutSlope>cut_parameters::step);
 if(b.type==FilterType::LowShelf||b.type==FilterType::HighShelf||b.type==FilterType::TiltShelf)return b.cutSlope==0||b.cutSlope>cut_parameters::step;
 return b.type!=FilterType::FlatTilt;
}
// The running histories of a band's sections as integrator states, for another filter with the poles of that band.
struct BandStates {
 FilterType type=FilterType::Bell;Placement placement=Placement::Stereo;double frequency=0,slope=0;std::size_t count=0;
 std::array<std::array<IntegratorState,cutMaxSections>,2> state{};   // by channel and section; a mono placement uses the first channel
 bool fits(FilterType t,Placement p,double f,double s,std::size_t sections) const noexcept {return count&&count==sections&&type==t&&placement==p&&slope==s&&sharesHistory(frequency,f);}
};
class ParametricEQ {
public: static constexpr std::size_t capacity=eq_parameters::capacity;
private:
 static constexpr std::size_t maxSections=std::max(cutMaxSections,powerLawSections);
public:
 // Coefficients only, prepared outside audio. Runtime filter states never cross threads.
 class PreparedBand {friend class ParametricEQ;std::array<BiquadCoefficients,maxSections> coefficients_{};BandConfig config_{};bool used_=false,linearTarget_=false;std::size_t count_=0;double fs_=0,scale_=eq_parameters::scaleDefault;public:Placement placement()const noexcept{return config_.placement;}};
private:
 struct Slot {std::array<RoutedBiquad,maxSections> filter{};PreparedBand plan{};};
 // A compatible edit glides: one filter keeps its state and its coefficients move linearly to the new set. Any other edit
 // crossfades from the old filter to a fresh one.
 struct Transition {Slot old{};std::size_t remaining=0,total=0;bool glide=false;};
 std::array<Slot,capacity> slots_{};std::array<Transition,capacity> transitions_{};std::array<Slot,capacity> staged_{};std::array<bool,capacity> stagedChange_{};double fs_=48000,gainScale_=eq_parameters::scaleDefault;bool linearDesignOnly_=false;
 static void run(Slot& b,double& l,double& r) noexcept {if(b.plan.used_&&b.plan.config_.enabled)for(std::size_t i=0;i<b.plan.count_;++i)b.filter[i].process(l,r);}
 // Up to blockMax samples, section after section.
 static void run(Slot& b,double* l,double* r,std::size_t n) noexcept {
  if(!b.plan.used_||!b.plan.config_.enabled)return;
  const auto placement=b.plan.config_.placement;
  if(placement!=Placement::Mid&&placement!=Placement::Side){for(std::size_t i=0;i<b.plan.count_;++i)b.filter[i].process(l,r,n);return;}
  std::array<double,blockMax> m,s;
  for(std::size_t i=0;i<n;++i){const auto ms=midSide(l[i],r[i]);m[i]=ms.mid;s[i]=ms.side;}
  for(std::size_t i=0;i<b.plan.count_;++i)b.filter[i].process(m.data(),s.data(),n);
  for(std::size_t i=0;i<n;++i){l[i]=m[i]+s[i];r[i]=m[i]-s[i];}
 }
 void step(std::size_t slot,double& l,double& r) noexcept {
  auto& t=transitions_[slot];if(!t.remaining){run(slots_[slot],l,r);return;}
  if(t.glide){glide(slots_[slot],t);run(slots_[slot],l,r);--t.remaining;return;}
  double oldL=l,oldR=r;run(t.old,oldL,oldR);run(slots_[slot],l,r);const double mix=fadeShape(static_cast<double>(t.total-t.remaining+1)/static_cast<double>(t.total));l=oldL+(l-oldL)*mix;r=oldR+(r-oldR)*mix;--t.remaining;
 }
 static bool instantiate(const PreparedBand& plan,Slot& out) noexcept {
  Slot fresh;fresh.plan=plan;for(std::size_t i=0;i<plan.count_;++i)if(!fresh.filter[i].configure(plan.coefficients_[i],plan.config_.placement))return false;out=fresh;return true;
 }
 // Effective slope order of a band in dB/oct (0 = default 12 dB/oct two-pole section). A history of another order does not fit.
 static double bandOrder(const BandConfig& b) noexcept {
  if(!supportsSlope(b.type))return 0;
  if(b.cutSlope==0)return 12;
  if(b.type==FilterType::Bell||b.type==FilterType::BandPass)return b.cutSlope<=12?12:b.cutSlope;
  return b.cutSlope;
 }
 // Flat Tilt moves all its poles and zeros with the slope, so a kept history overshoots after a large change. From about
 // 2 dB/oct on, the crossfade is the quieter one.
 static constexpr double tiltGlide=2;
 static double tilt(const PreparedBand& b) noexcept {return b.config_.type==FilterType::FlatTilt?b.config_.tiltSlope*b.scale_/100.:0;}
 static bool compatible(const PreparedBand& a,const PreparedBand& b) noexcept {
  return a.used_&&b.used_&&a.config_.enabled&&b.config_.enabled&&!a.linearTarget_&&!b.linearTarget_&&a.count_==b.count_&&
   a.config_.type==b.config_.type&&bandOrder(a.config_)==bandOrder(b.config_)&&std::abs(tilt(a)-tilt(b))<=tiltGlide&&a.config_.placement==b.config_.placement&&sharesHistory(a.config_.frequency,b.config_.frequency);
 }
 // `fresh` is already instantiated from the new plan.
 void install(std::size_t i,Slot& fresh,std::size_t fadeSamples) noexcept {
  const bool glide=compatible(slots_[i].plan,fresh.plan);
  if(glide)for(std::size_t k=0;k<fresh.plan.count_;++k)fresh.filter[k].adoptState(slots_[i].filter[k]);
  if(fadeSamples)transitions_[i]={slots_[i],fadeSamples,fadeSamples,glide};
  slots_[i]=fresh;
 }
 static void glide(Slot& s,const Transition& t) noexcept {
  const double mix=fadeShape(static_cast<double>(t.total-t.remaining+1)/static_cast<double>(t.total));
  for(std::size_t k=0;k<s.plan.count_;++k)s.filter[k].glide(t.remaining==1?s.plan.coefficients_[k]:blend(t.old.plan.coefficients_[k],s.plan.coefficients_[k],mix));
 }
 static bool samePlan(const PreparedBand& a,const PreparedBand& b) noexcept {
  if(a.used_!=b.used_)return false;
  if(!a.used_)return true;
  const auto& x=a.config_;const auto& y=b.config_;
  return a.fs_==b.fs_&&a.scale_==b.scale_&&a.linearTarget_==b.linearTarget_&&x.type==y.type&&x.placement==y.placement&&x.frequency==y.frequency&&x.gain==y.gain&&x.q==y.q&&x.enabled==y.enabled&&x.cutSlope==y.cutSlope&&x.tiltSlope==y.tiltSlope&&x.brickwall==y.brickwall;
 }
 static bool validPlacement(Placement p) noexcept {return p==Placement::Stereo||p==Placement::Left||p==Placement::Right||p==Placement::Mid||p==Placement::Side;}
public:
 bool prepare(double fs) noexcept {if(!std::isfinite(fs)||fs<=20)return false;fs_=fs;gainScale_=eq_parameters::scaleDefault;linearDesignOnly_=false;slots_={};transitions_={};return true;}
 double sampleRate() const noexcept {return fs_;}
 bool linearDesignOnly() const noexcept {return linearDesignOnly_;}
 // This mode holds magnitude-only targets. It is not a processing bank.
 bool setLinearDesignOnlyStopped(bool enabled) noexcept {
  for(std::size_t i=0;i<capacity;++i){if(transitions_[i].remaining||(!enabled&&slots_[i].plan.linearTarget_))return false;}
  linearDesignOnly_=enabled;return true;
 }
 double gainScale() const noexcept {return gainScale_;}
 static bool validGainScale(double scale) noexcept {return std::isfinite(scale)&&scale>=eq_parameters::scaleMin&&scale<=eq_parameters::scaleMax;}
 static bool prepareBand(double fs,BandConfig b,PreparedBand& out,double scale=eq_parameters::scaleDefault,bool linearDesignOnly=false) noexcept {
  if(!validGainScale(scale))return false;
  if(!validPlacement(b.placement)||!validFrequency(fs,b.frequency)||b.frequency<eq_parameters::frequencyMin||b.frequency>eq_parameters::frequencyMax||!std::isfinite(b.q)||b.q<eq_parameters::qMin||b.q>eq_parameters::qMax||!std::isfinite(b.gain)||b.gain<eq_parameters::gainMin||b.gain>eq_parameters::gainMax)return false;
  if(!std::isfinite(b.tiltSlope)||b.tiltSlope<tilt_parameters::min||b.tiltSlope>tilt_parameters::max||!std::isfinite(b.cutSlope)||(b.cutSlope!=0&&!validContinuousSlope(b.cutSlope)))return false;
  if(b.brickwall&&b.type!=FilterType::LowCut&&b.type!=FilterType::HighCut)return false;
  PreparedBand fresh;fresh.fs_=fs;fresh.scale_=scale;fresh.config_=b;b.gain*=scale/100.;b.tiltSlope*=scale/100.;fresh.used_=true;fresh.count_=1;std::optional<BiquadCoefficients> c;bool designed=false;
  switch(b.type){
  case FilterType::Bell:{
   if(b.cutSlope!=0&&std::fmod(b.cutSlope,12.)!=0.){if(!linearDesignOnly)return false;fresh.linearTarget_=true;fresh.count_=0;designed=true;break;}
   if(b.cutSlope<=12)c=bell(fs,b.frequency,b.q,b.gain);
   else{auto d=butterworthBell(fs,b.frequency,static_cast<unsigned>(b.cutSlope),b.q,b.gain);if(!d)return false;fresh.count_=d->count;std::copy_n(d->coefficients.begin(),d->count,fresh.coefficients_.begin());designed=true;}
   break;
  }
  case FilterType::LowShelf:case FilterType::HighShelf:case FilterType::TiltShelf:{
   if(b.cutSlope!=0&&!discreteSlope(b.cutSlope)){if(!linearDesignOnly)return false;fresh.linearTarget_=true;fresh.count_=0;designed=true;break;}
   if(b.cutSlope==0||b.cutSlope==12){
    c=b.type==FilterType::LowShelf?lowShelf(fs,b.frequency,b.q,b.gain):b.type==FilterType::HighShelf?highShelf(fs,b.frequency,b.q,b.gain):tiltShelf(fs,b.frequency,b.q,b.gain);
   }else{
    auto d=butterworthShelf(fs,b.frequency,static_cast<unsigned>(b.cutSlope),b.type!=FilterType::LowShelf,b.q,b.gain,b.type==FilterType::TiltShelf);
    if(!d)return false;fresh.count_=d->count;std::copy_n(d->coefficients.begin(),d->count,fresh.coefficients_.begin());designed=true;
   }
   break;
  }
  case FilterType::LowCut:case FilterType::HighCut:
   if(b.brickwall||(b.cutSlope!=0&&!discreteSlope(b.cutSlope))){
    if(!linearDesignOnly)return false;
    fresh.linearTarget_=true;fresh.count_=0;designed=true;break;
   }
   if(!b.cutSlope)c=b.type==FilterType::LowCut?lowCut(fs,b.frequency,b.q):highCut(fs,b.frequency,b.q);
   else {auto d=butterworthCut(fs,b.frequency,static_cast<unsigned>(b.cutSlope),b.type==FilterType::LowCut?CutDirection::HighPass:CutDirection::LowPass,b.q);if(!d)return false;fresh.count_=d->count;std::copy_n(d->coefficients.begin(),d->count,fresh.coefficients_.begin());designed=true;}break;
  case FilterType::Notch:c=notch(fs,b.frequency,b.q);break;
  case FilterType::BandPass:{
   if(b.cutSlope!=0&&std::fmod(b.cutSlope,12.)!=0.){if(!linearDesignOnly)return false;fresh.linearTarget_=true;fresh.count_=0;designed=true;break;}
   if(b.cutSlope<=12)c=bandPass(fs,b.frequency,b.q);
   else{auto d=butterworthBandPass(fs,b.frequency,static_cast<unsigned>(b.cutSlope),b.q);if(!d)return false;fresh.count_=d->count;std::copy_n(d->coefficients.begin(),d->count,fresh.coefficients_.begin());designed=true;}
   break;
  }
  case FilterType::AllPass:c=allPass(fs,b.frequency,b.q);break;
  case FilterType::FlatTilt:{auto t=flatTilt(fs,b.frequency,b.tiltSlope);if(!t)return false;fresh.count_=t->count;std::copy_n(t->coefficients.begin(),t->count,fresh.coefficients_.begin());designed=true;break;}
  default:return false;
  }
  if(!designed){if(!c)return false;fresh.coefficients_[0]=*c;}
  out=fresh;return true;
 }
 static PreparedBand prepareRemoval(double fs) noexcept {PreparedBand p;p.fs_=fs;return p;}
 // Called exclusively by the audio owner or while stopped. No coefficient design here.
 bool applyPrepared(std::size_t slot,const PreparedBand& prepared,std::size_t fadeSamples=0) noexcept {
  if(slot>=capacity||prepared.fs_!=fs_||(prepared.linearTarget_&&!linearDesignOnly_)||(prepared.used_&&prepared.scale_!=gainScale_)||transitions_[slot].remaining)return false;
  Slot fresh;if(!instantiate(prepared,fresh))return false;
  install(slot,fresh,fadeSamples);return true;
 }
 using PreparedBank=std::array<PreparedBand,capacity>;
 // Called on the audio owner at a block boundary. Stage all changed slots before
 // mutating the bank; a failed check leaves it untouched.
 std::optional<std::size_t> applyPreparedBank(const PreparedBank& plans,std::size_t fadeSamples=0,std::optional<double> targetScale={}) noexcept {
  if(!stageBank(plans,targetScale))return {};
  std::size_t count=0;for(std::size_t i=0;i<capacity;++i)count+=installStaged(i,fadeSamples);
  return count;
 }
 // The same in two steps, so that the fades of the slots need not all run at once: stageBank checks and takes the bank, then
 // installStaged changes one slot; false if it stays as it is. Until then a slot runs as before. No other edit in between.
 bool stageBank(const PreparedBank& plans,std::optional<double> targetScale={}) noexcept {
  const double scale=targetScale.value_or(gainScale_);if(linearDesignOnly_||!validGainScale(scale))return false;
  for(std::size_t i=0;i<capacity;++i){const auto& p=plans[i];if(transitions_[i].remaining||p.fs_!=fs_||p.linearTarget_||(p.used_&&p.scale_!=scale))return false;}
  std::array<bool,capacity> changed{};
  for(std::size_t i=0;i<capacity;++i){if(samePlan(slots_[i].plan,plans[i]))continue;if(!instantiate(plans[i],staged_[i]))return false;changed[i]=true;}
  stagedChange_=changed;gainScale_=scale;return true;
 }
 bool installStaged(std::size_t slot,std::size_t fadeSamples) noexcept {
  if(!stagedChange_[slot])return false;
  install(slot,staged_[slot],fadeSamples);stagedChange_[slot]=false;return true;
 }
 std::size_t transitionRemaining(std::size_t slot)const noexcept{return slot<capacity?transitions_[slot].remaining:0;}
 bool transitioning(std::size_t slot) const noexcept {return slot<capacity&&transitions_[slot].remaining!=0;}
 bool configure(std::size_t slot,BandConfig b) noexcept {PreparedBand p;if(slot>=capacity||!prepareBand(fs_,b,p,gainScale_,linearDesignOnly_)||!applyPrepared(slot,p))return false;for(auto& f:slots_[slot].filter)f.reset();return true;} // stopped edit, starts from silence
 // Stopped-only transactional re-design, preserving unscaled band configurations.
 bool setGainScaleStopped(double scale) noexcept {
  if(!validGainScale(scale))return false;
  auto next=slots_;
  for(std::size_t i=0;i<capacity;++i){if(transitions_[i].remaining)return false;if(!occupied(i))continue;PreparedBand p;if(!prepareBand(fs_,slots_[i].plan.config_,p,scale,linearDesignOnly_)||!instantiate(p,next[i]))return false;}
  slots_=next;gainScale_=scale;return true;
 }
 bool remove(std::size_t slot) noexcept {if(slot>=capacity)return false;slots_[slot]={};transitions_[slot]={};return true;}
 bool occupied(std::size_t slot) const noexcept {return slot<capacity&&slots_[slot].plan.used_;}
 std::optional<BandConfig> config(std::size_t slot) const noexcept {if(!occupied(slot))return {};return slots_[slot].plan.config_;}
 // Stopped edit only. Preserve cascade order by allowing a split only into the immediately following empty slot.
 // Otherwise intervening bands could change mixed-placement matrix ordering. Caller can manage slot insertion later.
 bool split(std::size_t source,std::size_t destination,bool midSide) noexcept {
  if(source>=capacity-1||destination!=source+1||!occupied(source)||occupied(destination)||transitioning(source)||transitioning(destination))return false;
  if(slots_[source].plan.linearTarget_)return false;
  auto pair=splitStereoBand(slots_[source].plan.config_,midSide);if(!pair)return false;
  PreparedBand a,c;Slot sa,sc;if(!prepareBand(fs_,(*pair)[0],a,gainScale_)||!prepareBand(fs_,(*pair)[1],c,gainScale_)||!instantiate(a,sa)||!instantiate(c,sc))return false;
  slots_[source]=sa;slots_[destination]=sc;return true;
 }
 void reset() noexcept {for(std::size_t i=0;i<capacity;++i){auto& t=transitions_[i];if(t.remaining&&t.glide){t.remaining=1;glide(slots_[i],t);}for(auto& f:slots_[i].filter)f.reset();}transitions_={};}
 bool process(double& l,double& r) noexcept {if(linearDesignOnly_)return false;for(std::size_t slot=0;slot<capacity;++slot)step(slot,l,r);return true;}
 // One band over a block of up to blockMax samples. Band after band over the block gives the output of process().
 static constexpr std::size_t blockMax=128;
 void processBand(std::size_t slot,double* l,double* r,std::size_t n) noexcept {
  std::size_t i=0;for(;i<n&&transitions_[slot].remaining;++i)step(slot,l[i],r[i]);
  if(i<n)run(slots_[slot],l+i,r+i,n-i);
 }
 // The next four serve a dynamic stage that runs a band in one piece with its moving gain (DynamicEQ::whole). Audio owner.
 // The band as it was before the running edit.
 void processPrevious(std::size_t slot,double* l,double* r,std::size_t n) noexcept {run(transitions_[slot].remaining?transitions_[slot].old:slots_[slot],l,r,n);}
 // Ends the running edit of a band that is not heard.
 void settle(std::size_t slot) noexcept {auto& t=transitions_[slot];if(!t.remaining)return;if(t.glide){t.remaining=1;glide(slots_[slot],t);}t.remaining=0;}
 // An enabled band with sections that is exactly this filter; `gain` after Gain Scale, `slope` on the grid of sectionSlope.
 bool matches(std::size_t slot,FilterType type,Placement placement,double frequency,double q,double slope,double gain) const noexcept {
  const auto& p=slots_[slot].plan;const auto& c=p.config_;
  return p.used_&&c.enabled&&!p.linearTarget_&&c.type==type&&c.placement==placement&&c.frequency==frequency&&c.q==q&&sectionSlope(type,c.cutSlope)==slope&&c.gain*p.scale_/100.==gain;
 }
 // Samples until the slowest pole of the band has decayed by 40 dB, at most `limit`.
 std::size_t settlingSamples(std::size_t slot,std::size_t limit) const noexcept {
  const auto& b=slots_[slot].plan;double slowest=0;if(!b.used_||!b.config_.enabled)return 0;
  for(std::size_t i=0;i<b.count_;++i){const auto& c=b.coefficients_[i];const double d=c.a1*c.a1-4*c.a2;slowest=std::max(slowest,d<0?std::sqrt(c.a2):(std::abs(c.a1)+std::sqrt(d))*.5);}
  const double samples=slowest>0?std::log(.01)/std::log(slowest):0;
  return samples<double(limit)?static_cast<std::size_t>(std::ceil(samples)):limit;
 }
 BandStates history(std::size_t slot) const noexcept {
  BandStates h;const auto& b=slots_[slot];const auto& c=b.plan.config_;if(!b.plan.used_||!c.enabled||b.plan.count_>cutMaxSections)return h;
  h.type=c.type;h.placement=c.placement;h.frequency=c.frequency;h.slope=sectionSlope(c.type,c.cutSlope);h.count=b.plan.count_;
  for(std::size_t i=0;i<h.count;++i){const StateExchange x(b.plan.coefficients_[i]);for(unsigned ch=0;ch<2;++ch)h.state[ch][i]=x.toIntegrators(b.filter[i].state(ch));}
  return h;
 }
 void resume(std::size_t slot,const BandStates& h) noexcept {
  auto& b=slots_[slot];const auto& c=b.plan.config_;if(!b.plan.used_)return;
  const bool fits=h.fits(c.type,c.placement,c.frequency,sectionSlope(c.type,c.cutSlope),b.plan.count_);
  for(std::size_t i=0;i<b.plan.count_;++i){
   if(!fits){b.filter[i].reset();continue;}
   const StateExchange x(b.plan.coefficients_[i]);for(unsigned ch=0;ch<2;++ch)b.filter[i].resume(ch,x.toDirect(h.state[ch][i]));
  }
 }
 // Analog magnitude of one band in its affected component. The phase modes build this, so they need no detour over the
 // digital sections, which stop at Nyquist.
 static double analogMagnitude(const PreparedBand& b,double f) noexcept {
  if(!b.used_||!b.config_.enabled)return 1.;
  const auto& c=b.config_;const double r=f/c.frequency,gain=c.gain*b.scale_/100.;
  switch(c.type){
  case FilterType::Bell:{
   if(c.cutSlope==0||c.cutSlope==12)return std::sqrt(analog::bell(r,c.q,gain));
   if(gain==0)return 1.;
   const double a=std::pow(10.,gain/40.),M=c.cutSlope/12.,y=r>0?c.q*std::abs(r-1./r):0.;
   if(r==0)return 1.;
   if(y==0)return a*a;
   const double logY=2.*M*std::log(y);
   if(logY>60.)return 1.;
   if(logY<-60.)return a*a;
   const double ym=std::exp(logY);
   return std::sqrt((a*a+ym)/(1./(a*a)+ym));
  }
  case FilterType::LowShelf:case FilterType::HighShelf:case FilterType::TiltShelf:{
   if(c.cutSlope==0||c.cutSlope==12){
    if(c.type==FilterType::LowShelf)return std::sqrt(analog::lowShelf(r,c.q,gain));
    if(c.type==FilterType::HighShelf)return std::sqrt(analog::highShelf(r,c.q,gain));
    return std::sqrt(analog::highShelf(r,c.q,gain))*std::pow(10.,-gain/40);
   }
   if(discreteSlope(c.cutSlope))return std::abs(analogResponse(b,f));
   const double a=std::pow(10.,gain/20.),N=c.cutSlope/6.,logR=2.*N*std::log(std::max(r,1e-12));
   double mag=1.;
   if(c.type==FilterType::LowShelf)mag=logR>60.?1.:logR<-60.?a:std::sqrt((a*a+std::exp(logR))/(1.+std::exp(logR)));
   else mag=logR>60.?a:logR<-60.?1.:std::sqrt((1.+a*a*std::exp(logR))/(1.+std::exp(logR)));
   return c.type==FilterType::TiltShelf?mag*std::pow(10.,-gain/40.):mag;
  }
  case FilterType::LowCut:case FilterType::HighCut:
   return cutMagnitudeTarget(b.fs_,c.frequency,std::clamp(f,0.,b.fs_*.5),c.cutSlope!=0?c.cutSlope:2*cut_parameters::step,c.type==FilterType::LowCut?CutDirection::HighPass:CutDirection::LowPass,c.brickwall,c.q).value_or(0.);
  case FilterType::Notch:return std::sqrt(analog::notch(r,c.q));
  case FilterType::BandPass:{
   if(c.cutSlope==0||c.cutSlope==12)return std::sqrt(analog::bandPass(r,c.q));
   if(r==0)return 0.;
   const double M=c.cutSlope/12.,y=c.q*std::abs(r-1./r);
   if(y==0)return 1.;
   const double logY=2.*M*std::log(y);
   return logY>60.?0.:1./std::sqrt(1.+std::exp(logY));
  }
  case FilterType::FlatTilt:return std::pow(10.,c.tiltSlope*b.scale_/100.*std::log2(std::max(f,tilt_parameters::lowHz)/c.frequency)/20);
  case FilterType::AllPass:return 1.;
  }
  return 1.;
 }
 // The analog prototype of analogMagnitude with its phase, in the affected component. Natural Phase aims at this. Fraction and
 // Brickwall cuts have no prototype with a phase and return their magnitude. A Flat Tilt is the minimum-phase power law,
 // which the prepared sections match below the audio top, so their phase is taken there.
 static std::complex<double> analogResponse(const PreparedBand& b,double f) noexcept {
  if(!b.used_||!b.config_.enabled)return 1.;
  using H=std::complex<double>;
  const auto& c=b.config_;const double r=f/c.frequency,u=1-r*r,gain=c.gain*b.scale_/100.,a=std::pow(10.,gain/40.);
  switch(c.type){
  case FilterType::Bell:{
   if(c.cutSlope==0||c.cutSlope<=12)return H{u,r*a/c.q}/H{u,r/(a*c.q)};
   if(b.linearTarget_)return analogMagnitude(b,f);
   const unsigned M=static_cast<unsigned>(c.cutSlope)/12;const double g0=std::pow(a,1./double(M));
   H h=1.;
   for(unsigned k=1;k<=M;++k){
    const double theta=(2*double(k)-1)*pi/(2*double(M));
    const H p{-std::sin(theta),std::cos(theta)},cz=p*(g0/c.q),cp=p/(g0*c.q);
    h*=(H{u,0.}-H{0.,r}*cz)/(H{u,0.}-H{0.,r}*cp);
   }
   return h;
  }
  case FilterType::LowShelf:{
   if(c.cutSlope==0||c.cutSlope==12){const double damping=r*std::sqrt(a)/c.q;return a*H{a-r*r,damping}/H{1-a*r*r,damping};}
   if(b.linearTarget_)return analogMagnitude(b,f);
   const unsigned order=static_cast<unsigned>(c.cutSlope)/cut_parameters::step;H h=1.;
   if(order%2){const double a1=std::pow(10.,gain/(20.*order)),sa1=std::sqrt(a1);h*=H{a1,r*sa1}/H{1.,r*sa1};}
   const double a2=std::pow(10.,(2.*gain/double(order))/40.),sa2=std::sqrt(a2);
   for(unsigned k=order/2;k>0;--k){const double qk=(k==1?c.q/butterworthQ:1.)/(2*std::sin((2*k-1)*pi/(2*order))),d=r*sa2/qk;h*=a2*H{a2-r*r,d}/H{1-a2*r*r,d};}
   return h;
  }
  case FilterType::HighShelf:case FilterType::TiltShelf:{
   if(c.cutSlope==0||c.cutSlope==12){const double damping=r*std::sqrt(a)/c.q;return (c.type==FilterType::HighShelf?a:1.)*H{1-a*r*r,damping}/H{a-r*r,damping};}
   if(b.linearTarget_)return analogMagnitude(b,f);
   const unsigned order=static_cast<unsigned>(c.cutSlope)/cut_parameters::step;H h=1.;
   if(order%2){const double a1=std::pow(10.,gain/(20.*order)),sa1=std::sqrt(a1);h*=H{sa1,r*a1}/H{sa1,r};}
   const double a2=std::pow(10.,(2.*gain/double(order))/40.),sa2=std::sqrt(a2);
   for(unsigned k=order/2;k>0;--k){const double qk=(k==1?c.q/butterworthQ:1.)/(2*std::sin((2*k-1)*pi/(2*order))),d=r*sa2/qk;h*=a2*H{1-a2*r*r,d}/H{a2-r*r,d};}
   return c.type==FilterType::TiltShelf?h*std::pow(10.,-gain/40.):h;
  }
  case FilterType::Notch:return u/H{u,r/c.q};
  case FilterType::BandPass:{
   if(c.cutSlope==0||c.cutSlope<=12)return H{0,r/c.q}/H{u,r/c.q};
   if(b.linearTarget_)return analogMagnitude(b,f);
   const unsigned M=static_cast<unsigned>(c.cutSlope)/12;H h=1.;
   for(unsigned k=1;k<=M;++k){
    const double theta=(2*double(k)-1)*pi/(2*double(M));
    const H p{-std::sin(theta),std::cos(theta)},cp=p/c.q;
    h*=H{0.,r/c.q}/(H{u,0.}-H{0.,r}*cp);
   }
   return h;
  }
  case FilterType::AllPass:return H{u,-r/c.q}/H{u,r/c.q};
  case FilterType::LowCut:case FilterType::HighCut:{
   if(b.linearTarget_)return analogMagnitude(b,f);
   const unsigned order=c.cutSlope!=0?static_cast<unsigned>(c.cutSlope)/cut_parameters::step:2;
   const bool lowPass=c.type==FilterType::HighCut;H h=1;
   if(order%2)h*=(lowPass?H{1}:H{0,r})/H{1,r};
   for(unsigned k=order/2;k>0;--k){const double q=(k==1?c.q/butterworthQ:1.)/(2*std::sin((2*k-1)*pi/(2*order)));h*=(lowPass?1.:-r*r)/H{u,r/q};}
   return h;
  }
  case FilterType::FlatTilt:{
   const double e=c.tiltSlope*b.scale_/100./(20*std::log10(2.)),x=std::clamp(std::log2(std::max(f,1.)/500.)/2,0.,1.),w=x*x*(3-2*x);
   return std::polar(analogMagnitude(b,f),w*e*pi/2+(1-w)*std::arg(preparedResponse(b,f)));
  }
  }
  return 1.;
 }
 std::optional<double> targetMagnitude(std::size_t slot,double f) const noexcept {
  if(slot>=capacity||!std::isfinite(f)||f<0||f>fs_*.5)return {};
  const double magnitude=analogMagnitude(slots_[slot].plan,f);
  return std::isfinite(magnitude)?std::optional<double>{magnitude}:std::nullopt;
 }
 // Target transfer response (not the instantaneous crossfade). Query only while stopped or on a separate control-owned model.
 struct Response {std::complex<double> ll=1,lr=0,rl=0,rr=1;};
 // Scalar response in the band's affected component (L/R/M/S or stereo).
 // Expose the prepared coefficients, not a second filter design.
 static std::complex<double> preparedResponse(const PreparedBand& b,double f) noexcept {
  return !b.used_||!b.config_.enabled?1.:preparedResponse(b,f,std::polar(1.,-2*pi*f/b.fs_));
 }
 // z1 = exp(-j w) at f, for a caller with many bands.
 static std::complex<double> preparedResponse(const PreparedBand& b,double f,std::complex<double> z1) noexcept {
  if(!b.used_||!b.config_.enabled)return 1.;
  if(b.linearTarget_)return analogMagnitude(b,f);
  std::complex<double> h=1;
  for(std::size_t i=0;i<b.count_;++i)h*=b.coefficients_[i].response(z1);
  return h;
 }
 // What a phase mode aims at for this band: linear phase takes the analog magnitude, Natural Phase the analog response with its phase.
 static std::complex<double> phaseModeResponse(const PreparedBand& b,double f,bool linear) noexcept {
  if(!linear)return analogResponse(b,f);
  return !b.used_||!b.config_.enabled||b.config_.type==FilterType::AllPass?preparedResponse(b,f):analogMagnitude(b,f);
 }
 static Response cascadeResponse(Response out,std::complex<double> h,Placement placement) noexcept {
  Response m;
  switch(placement){case Placement::Stereo:m.ll=m.rr=h;break;case Placement::Left:m.ll=h;break;case Placement::Right:m.rr=h;break;case Placement::Mid:m.ll=m.rr=(h+1.)*.5;m.lr=m.rl=(h-1.)*.5;break;case Placement::Side:m.ll=m.rr=(h+1.)*.5;m.lr=m.rl=(1.-h)*.5;break;}
  return {m.ll*out.ll+m.lr*out.rl,m.ll*out.lr+m.lr*out.rr,m.rl*out.ll+m.rr*out.rl,m.rl*out.lr+m.rr*out.rr};
 }
 Response response(double f) const noexcept {
  Response out;for(const auto& slot:slots_){const auto& b=slot.plan;if(b.used_&&b.config_.enabled)out=cascadeResponse(out,linearDesignOnly_?phaseModeResponse(b,f,true):preparedResponse(b,f),b.config_.placement);}
  return out;
 }
};
}


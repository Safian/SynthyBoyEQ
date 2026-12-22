#pragma once
#include <array>
#include <ParametricEQ/ParameterContract.h>
#include <cstddef>
#include <cstdint>
#include <StereoProcessing/StereoProcessing.h>
#include <TiltShelfFilter/TiltShelfFilter.h>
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
class ParametricEQ {
public: static constexpr std::size_t capacity=eq_parameters::capacity;
private:
 static constexpr std::size_t maxSections=std::max(cutMaxSections,std::max(powerLawPairs,std::size_t{2}));
public:
 // Coefficients only, prepared outside audio. Runtime filter states never cross threads.
 class PreparedBand {friend class ParametricEQ;std::array<BiquadCoefficients,maxSections> coefficients_{};BandConfig config_{};bool used_=false,linearTarget_=false;std::size_t count_=0;double fs_=0,scale_=eq_parameters::scaleDefault;};
private:
 struct Slot {std::array<RoutedBiquad,maxSections> filter{};PreparedBand plan{};};
 struct Transition {Slot old{};std::size_t remaining=0,total=0;};
 std::array<Slot,capacity> slots_{};std::array<Transition,capacity> transitions_{};std::array<Slot,capacity> staged_{};double fs_=48000,gainScale_=eq_parameters::scaleDefault;bool linearDesignOnly_=false;
 static void run(Slot& b,double& l,double& r) noexcept {if(b.plan.used_&&b.plan.config_.enabled)for(std::size_t i=0;i<b.plan.count_;++i)b.filter[i].process(l,r);}
 static bool instantiate(const PreparedBand& plan,Slot& out) noexcept {
  Slot fresh;fresh.plan=plan;for(std::size_t i=0;i<plan.count_;++i)if(!fresh.filter[i].configure(plan.coefficients_[i],plan.config_.placement))return false;out=fresh;return true;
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
  case FilterType::Bell:c=bell(fs,b.frequency,b.q,b.gain);break;
  case FilterType::LowShelf:c=lowShelf(fs,b.frequency,b.q,b.gain);break;
  case FilterType::HighShelf:c=highShelf(fs,b.frequency,b.q,b.gain);break;
  case FilterType::LowCut:case FilterType::HighCut:
   if(b.brickwall||(b.cutSlope!=0&&!discreteSlope(b.cutSlope))){
    if(!linearDesignOnly||b.placement!=Placement::Stereo)return false;
    fresh.linearTarget_=true;fresh.count_=0;designed=true;break;
   }
   if(!b.cutSlope)c=b.type==FilterType::LowCut?lowCut(fs,b.frequency,b.q):highCut(fs,b.frequency,b.q);
   else {auto d=butterworthCut(fs,b.frequency,static_cast<unsigned>(b.cutSlope),b.type==FilterType::LowCut?CutDirection::HighPass:CutDirection::LowPass);if(!d)return false;fresh.count_=d->count;std::copy_n(d->coefficients.begin(),d->count,fresh.coefficients_.begin());designed=true;}break;
  case FilterType::Notch:c=notch(fs,b.frequency,b.q);break;
  case FilterType::BandPass:c=bandPass(fs,b.frequency,b.q);break;
  case FilterType::AllPass:c=allPass(fs,b.frequency,b.q);break;
  case FilterType::TiltShelf:{auto t=tiltShelf(fs,b.frequency,b.q,b.gain);if(!t)return false;std::copy(t->begin(),t->end(),fresh.coefficients_.begin());fresh.count_=2;designed=true;break;}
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
  if(fadeSamples)transitions_[slot]={slots_[slot],fadeSamples,fadeSamples};
  slots_[slot]=fresh;return true;
 }
 using PreparedBank=std::array<PreparedBand,capacity>;
 // Called on the audio owner at a block boundary. Stage all changed slots before
 // mutating the bank; a failed check leaves it untouched. Fixed-size stack scratch.
 std::optional<std::size_t> applyPreparedBank(const PreparedBank& plans,std::size_t fadeSamples=0,std::optional<double> targetScale={}) noexcept {
  const double scale=targetScale.value_or(gainScale_);if(linearDesignOnly_||!validGainScale(scale))return {};
  for(std::size_t i=0;i<capacity;++i){const auto& p=plans[i];if(transitions_[i].remaining||p.fs_!=fs_||p.linearTarget_||(p.used_&&p.scale_!=scale))return {};}
  std::array<bool,capacity> changed{};std::size_t count=0;
  for(std::size_t i=0;i<capacity;++i){if(samePlan(slots_[i].plan,plans[i]))continue;if(!instantiate(plans[i],staged_[i]))return {};changed[i]=true;++count;}
  for(std::size_t i=0;i<capacity;++i){if(!changed[i])continue;if(fadeSamples)transitions_[i]={slots_[i],fadeSamples,fadeSamples};slots_[i]=staged_[i];}
  gainScale_=scale;return count;
 }
 std::size_t transitionRemaining(std::size_t slot)const noexcept{return slot<capacity?transitions_[slot].remaining:0;}
 bool transitioning(std::size_t slot) const noexcept {return slot<capacity&&transitions_[slot].remaining!=0;}
 bool configure(std::size_t slot,BandConfig b) noexcept {PreparedBand p;return slot<capacity&&prepareBand(fs_,b,p,gainScale_,linearDesignOnly_)&&applyPrepared(slot,p);}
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
 void reset() noexcept {for(auto& b:slots_)for(auto& f:b.filter)f.reset();transitions_={};}
 bool process(double& l,double& r) noexcept {if(linearDesignOnly_)return false;for(std::size_t slot=0;slot<capacity;++slot){auto& t=transitions_[slot];if(!t.remaining){run(slots_[slot],l,r);continue;}double oldL=l,oldR=r;run(t.old,oldL,oldR);run(slots_[slot],l,r);const double mix=static_cast<double>(t.total-t.remaining+1)/static_cast<double>(t.total);l=oldL+(l-oldL)*mix;r=oldR+(r-oldR)*mix;--t.remaining;}return true;}
 // Analog-frequency magnitude target for the causal phase-design backend. Map each
 // band's analog frequency ratio back into its original prewarped digital prototype.
 std::optional<double> analogMagnitude(double f) const noexcept {
  if(!std::isfinite(f)||f<0||f>fs_*.5||linearDesignOnly_)return {};
  double magnitude=1;
  for(const auto& slot:slots_){const auto& b=slot.plan;if(!b.used_||!b.config_.enabled)continue;
   if(b.linearTarget_||b.config_.placement!=Placement::Stereo||b.config_.type==FilterType::AllPass)return {};
   const double fc=b.config_.frequency;
   const double angle=2*std::atan((f/fc)*std::tan(pi*fc/fs_));
   for(std::size_t i=0;i<b.count_;++i)magnitude*=std::abs(b.coefficients_[i].response(angle));
  }
  return std::isfinite(magnitude)?std::optional<double>{magnitude}:std::nullopt;
 }
 // Target transfer response (not the instantaneous crossfade). Query only while stopped or on a separate control-owned model.
 struct Response {std::complex<double> ll=1,lr=0,rl=0,rr=1;};
 // Scalar response in the band's affected component (L/R/M/S or stereo).
 // Expose the prepared coefficients, not a second filter design.
 static std::complex<double> preparedResponse(const PreparedBand& b,double f) noexcept {
  if(!b.used_||!b.config_.enabled)return 1.;
  if(b.linearTarget_){const auto& c=b.config_;return cutMagnitudeTarget(b.fs_,c.frequency,std::clamp(f,0.,b.fs_*.5),c.cutSlope,c.type==FilterType::LowCut?CutDirection::HighPass:CutDirection::LowPass,c.brickwall).value_or(0.);}
  std::complex<double> h=1;
  for(std::size_t i=0;i<b.count_;++i)h*=b.coefficients_[i].response(2*pi*f/b.fs_);
  return h;
 }
 static Response cascadeResponse(Response out,std::complex<double> h,Placement placement) noexcept {
  Response m;
  switch(placement){case Placement::Stereo:m.ll=m.rr=h;break;case Placement::Left:m.ll=h;break;case Placement::Right:m.rr=h;break;case Placement::Mid:m.ll=m.rr=(h+1.)*.5;m.lr=m.rl=(h-1.)*.5;break;case Placement::Side:m.ll=m.rr=(h+1.)*.5;m.lr=m.rl=(1.-h)*.5;break;}
  return {m.ll*out.ll+m.lr*out.rl,m.ll*out.lr+m.lr*out.rr,m.rl*out.ll+m.rr*out.rl,m.rl*out.lr+m.rr*out.rr};
 }
 Response response(double f) const noexcept {
  Response out;for(const auto& slot:slots_){const auto& b=slot.plan;if(b.used_&&b.config_.enabled)out=cascadeResponse(out,preparedResponse(b,f),b.config_.placement);}
  return out;
 }
};
}


#pragma once
#include <PresetManager/PresetManager.h>
#include <string_view>
#include <cmath>
#include <type_traits>

namespace synthyboy::mpc {
// Times and ratios are logarithmic, so that the short and low values get most of the travel. The engine also takes 0 ms, which a
// logarithmic dial cannot have: these are the lowest values of the dials.
inline constexpr double attackDialMin=.1,releaseDialMin=1;
// One binding dispatch for reads and edits. Reads never copy PluginConfig.
class PageBinding {
 using Config=plugin::PluginConfig;
 using Slot=std::optional<std::size_t>;
 template<class State>
 static std::optional<double> access(State& s,std::string_view owner,std::string_view key,Slot slot,std::optional<double> write={}) noexcept {
  using namespace dsp;
  constexpr bool mutableState=!std::is_const_v<State>;
  auto* d=slot&&*slot<s.dynamics.size()&&s.bands[*slot]&&s.dynamics[*slot]?&*s.dynamics[*slot]:nullptr;
  auto number=[&](auto& value,double lo,double hi)->std::optional<double>{
   if constexpr(mutableState)if(write)value=lo+*write*(hi-lo);
   return (value-lo)/(hi-lo);
  };
  auto logarithmic=[&](auto& value,double lo,double hi)->std::optional<double>{
   if constexpr(mutableState)if(write)value=*write<=0?lo:*write>=1?hi:lo*std::pow(hi/lo,*write);
   return value<=lo?0.:std::log(value/lo)/std::log(hi/lo);
  };
  auto choice=[&](auto& value,auto off,auto on)->std::optional<double>{
   if constexpr(mutableState)if(write)value=*write>=.5?on:off;
   if(value==off)return 0.;
   if(value==on)return 1.;
   return {};
  };
#define NUM(o,k,v,l,h) if(owner==o&&key==k){return number(v,l,h);}
#define LOG(o,k,v,l,h) if(owner==o&&key==k){return logarithmic(v,l,h);}
#define BOOL(o,k,v) if(owner==o&&key==k)return choice(v,false,true);
#define CHOICE(o,k,v,a,b) if(owner==o&&key==k)return choice(v,a,b);
  NUM("ParametricEQ","gainScale",s.staticGainScale,eq_parameters::scaleMin,eq_parameters::scaleMax)
  NUM("Limiter","thresholdDb",s.limiter.thresholdDb,limiter_parameters::thresholdMin,limiter_parameters::thresholdMax)
  NUM("Limiter","ceilingDb",s.limiter.ceilingDb,limiter_parameters::ceilingMin,limiter_parameters::ceilingMax)
  LOG("Limiter","releaseMs",s.limiter.releaseMs,releaseDialMin,limiter_parameters::releaseMax)
  NUM("Limiter","lookaheadMs",s.limiter.lookaheadMs,limiter_parameters::lookaheadMin,limiter_parameters::lookaheadMax)
  NUM("Limiter","channelLink",s.limiter.channelLink,limiter_parameters::linkMin,limiter_parameters::linkMax)
  NUM("SpectralDynamics","thresholdDb",s.advanced.spectral.thresholdDb,spectral_parameters::thresholdDb_min,spectral_parameters::thresholdDb_max)
  NUM("SpectralDynamics","rangeDb",s.advanced.spectral.rangeDb,spectral_parameters::rangeDb_min,spectral_parameters::rangeDb_max)
  LOG("SpectralDynamics","attackMs",s.advanced.spectral.attackMs,attackDialMin,spectral_parameters::attackMs_max)
  LOG("SpectralDynamics","releaseMs",s.advanced.spectral.releaseMs,releaseDialMin,spectral_parameters::releaseMs_max)
  NUM("SpectralDynamics","density",s.advanced.spectral.density,spectral_parameters::density_min,spectral_parameters::density_max)
  NUM("SpectralDynamics","tilt",s.advanced.spectral.tiltDbPerOct,spectral_parameters::tilt_min,spectral_parameters::tilt_max)
  NUM("OutputProcessing","inputGainDb",s.output.inputGainDb,output_parameters::inputGainMin,output_parameters::inputGainMax)
  NUM("OutputProcessing","outputGainDb",s.output.outputGainDb,output_parameters::outputGainMin,output_parameters::outputGainMax)
  NUM("StereoBalance","balance",s.output.balance,balanceMin,balanceMax)
  NUM("StereoWidth","width",s.output.width,width_parameters::widthMin,width_parameters::widthMax)
  NUM("StereoWidth","midGainDb",s.output.midGainDb,width_parameters::midGainMin,width_parameters::midGainMax)
  NUM("StereoWidth","sideGainDb",s.output.sideGainDb,width_parameters::sideGainMin,width_parameters::sideGainMax)
  BOOL("Limiter","enabled",s.limiter.enabled)
  BOOL("SpectralDynamics","autoMode",s.advanced.spectral.autoTiming)
  BOOL("SpectralDynamics","autoThreshold",s.advanced.spectral.autoThreshold)
  BOOL("SpectralDynamics","autoRange",s.advanced.spectral.autoRange)
  BOOL("SpectralDynamics","externalSidechain",s.advanced.spectral.externalSidechain)
  BOOL("OutputProcessing","bypass",s.output.bypass)
  BOOL("OutputProcessing","polarity",s.output.invertPolarity)
  BOOL("StereoBalance","swap",s.output.swap)
  CHOICE("Limiter","mode",s.limiter.mode,LimiterMode::SamplePeak,LimiterMode::TruePeak)
  if(owner=="StereoWidth"&&key=="mono"){
   if constexpr(mutableState)if(write){
    if(*write>=.5)s.output.width=width_parameters::widthMin;
    else if(s.output.width==width_parameters::widthMin)s.output.width=width_parameters::widthDefault;
   }
   return s.output.width==width_parameters::widthMin?1.:0.;
  }
  if(!d)return {};
  NUM("DynamicEQ","rangeDb",d->rangeDb,dynamic_parameters::rangeMin,dynamic_parameters::rangeMax)
  NUM("DynamicsGainComputer","thresholdDb",d->thresholdDb,dynamics_parameters::thresholdMin,dynamics_parameters::thresholdMax)
  LOG("DynamicsGainComputer","ratio",d->ratio,dynamics_parameters::ratioMin,dynamics_parameters::ratioMax)
  NUM("DynamicsGainComputer","kneeDb",d->kneeDb,dynamics_parameters::kneeMin,dynamics_parameters::kneeMax)
  LOG("EnvelopeFollower","attackMs",d->attackMs,attackDialMin,envelope_parameters::attackMax)
  LOG("EnvelopeFollower","releaseMs",d->releaseMs,releaseDialMin,envelope_parameters::releaseMax)
  BOOL("DynamicEQ","enabled",d->enabled)
  BOOL("DynamicEQ","autoThreshold",d->autoThreshold)
  BOOL("EnvelopeFollower","autoTiming",d->autoTiming)
  CHOICE("SidechainDetector","source",d->source,DetectorSource::Internal,DetectorSource::External)
  CHOICE("SidechainDetector","triggerMode",d->trigger,TriggerMode::BandLinked,TriggerMode::Free)
  CHOICE("DynamicsGainComputer","mode",d->mode,DynamicsMode::CompressAbove,DynamicsMode::ExpandBelow)
  CHOICE("EnvelopeFollower","detector",d->detector,DetectorMode::Peak,DetectorMode::RMS)
#undef NUM
#undef LOG
#undef BOOL
#undef CHOICE
  return {};
 }
 static bool edit(Config& next,std::string_view owner,std::string_view key,double n,Slot slot) noexcept {
  return std::isfinite(n)&&n>=0&&n<=1&&access(next,owner,key,slot,n).has_value();
 }
public:
 static bool editConfig(Config& config,std::string_view owner,std::string_view key,double n,Slot slot={}) noexcept {
  return edit(config,owner,key,n,slot);
 }
 static std::optional<double> readConfig(const Config& config,std::string_view owner,std::string_view key,Slot slot={}) noexcept {
  return access(config,owner,key,slot);
 }
 static bool write(plugin::PresetManager& manager,std::string_view owner,std::string_view key,double n,Slot slot={}) {
  auto next=manager.state();
  return edit(next,owner,key,n,slot)&&manager.commitLive(next);
 }
 // All audio endpoints must be stopped before invoking this path.
 static bool writeStopped(plugin::PresetManager& manager,std::string_view owner,std::string_view key,double n,Slot slot={}) {
  auto next=manager.state();
  return edit(next,owner,key,n,slot)&&manager.commit(next);
 }
 static auto requestScheduled(plugin::PresetManager& manager,std::string_view owner,std::string_view key,double n,Slot slot={}) {
  auto next=manager.state();
  using Result=decltype(manager.requestScheduledAutomation(next));
  return edit(next,owner,key,n,slot)?manager.requestScheduledAutomation(next):Result{};
 }
 static std::optional<double> read(const plugin::PresetManager& manager,std::string_view owner,std::string_view key,Slot slot={}) noexcept {
  return access(manager.state(),owner,key,slot);
 }
};
}

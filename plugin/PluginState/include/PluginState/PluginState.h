#pragma once
#include <EQEngine/EQEngine.h>
#include <PresetsAutomation/PresetsAutomation.h>
#include <memory>
#include <sstream>
#include <iomanip>
#include <locale>
#include <limits>

namespace synthyboy::plugin {
// Value-only configuration snapshot. Audio histories, telemetry and transient UI are excluded.
struct PluginConfig {
 dsp::BandState bands{};
 std::array<std::optional<dsp::DynamicConfig>,dsp::ParametricEQ::capacity> dynamics{};
 OutputConfig output{};
 dsp::LimiterConfig limiter{};
 AdvancedConfig advanced{};
 int ditherBits=0;
 double staticGainScale=dsp::eq_parameters::scaleDefault;
 std::uint32_t nextBandId=1; // next persistent band id (BandConfig::id); only grows
};
// Staged initialization reuses canonical module validation. Never call on audio thread.
inline std::unique_ptr<EQEngine> prepareEngine(double fs,const PluginConfig& s){
 if(!dsp::validBandState(fs,s.bands))return {};
 auto next=std::make_unique<EQEngine>();if(!next->prepare(fs)||!next->bands().setLinearDesignOnlyStopped(s.advanced.linearPhaseTaps!=0))return {};
 for(std::size_t i=0;i<s.bands.size();++i){if(s.bands[i]&&!next->bands().configure(i,*s.bands[i]))return {};if(s.dynamics[i]&&!next->configureDynamic(i,*s.dynamics[i]))return {};}
 if(!next->configureGainScaleStopped(s.staticGainScale)||!next->configureOutput(s.output)||!next->configureLimiter(s.limiter)||!next->configureDither(s.ditherBits)||!next->configureAdvanced(s.advanced))return {};
 return next;
}
inline bool restoreEngine(std::unique_ptr<EQEngine>& engine,double fs,const PluginConfig& s){auto next=prepareEngine(fs,s);if(!next)return false;engine=std::move(next);return true;}
namespace state_detail {
 inline bool word(std::istream& i,const char* expected){std::string value;return static_cast<bool>(i>>value)&&value==expected;}
 inline bool boolean(std::istream& i,bool& b){int n;if(!(i>>n)||(n!=0&&n!=1))return false;b=n==1;return true;}
 template<class E> bool enumeration(std::istream& i,E& v){int n;if(!(i>>n))return false;v=static_cast<E>(n);return true;} // canonical validators check enum domains.
 template<class E> int number(E e)noexcept{return static_cast<int>(e);}
 // Canonical writer for settings that cannot change through a static transaction.
 inline void writeNonLive(std::ostream& o,const PluginConfig& s,bool includeDynamics=true){
 const auto& l=s.limiter;o<<"LIMITER "<<l.enabled<<' '<<l.thresholdDb<<' '<<l.ceilingDb<<' '<<l.releaseMs<<' '<<l.lookaheadMs<<' '<<l.channelLink<<' '<<number(l.mode)<<'\n';
 const auto& a=s.advanced;o<<"ADVANCED "<<a.linearPhaseTaps<<' '<<a.spectralFFT<<' '<<number(a.character)<<' '<<a.oversampling<<' '<<s.ditherBits<<' '<<a.naturalPhaseTaps<<'\n';
 const auto& q=a.spectral;o<<"SPECTRAL "<<q.thresholdDb<<' '<<q.rangeDb<<' '<<q.ratio<<' '<<q.attackMs<<' '<<q.releaseMs<<' '<<q.lowHz<<' '<<q.highHz<<' '<<q.tiltDbPerOct<<' '<<q.density<<' '<<q.stereoLink<<' '<<q.autoTiming<<' '<<q.autoThreshold<<' '<<q.autoRange<<' '<<q.externalSidechain<<'\n';
 o<<"EQ_SCALE "<<s.staticGainScale<<'\n';
 if(includeDynamics)for(std::size_t slot=0;slot<s.dynamics.size();++slot)if(s.dynamics[slot]){const auto& d=*s.dynamics[slot];o<<"DYNAMIC "<<slot<<' '<<number(d.type)<<' '<<number(d.placement)<<' '<<d.frequency<<' '<<d.q<<' '<<d.rangeDb<<' '<<d.thresholdDb<<' '<<d.ratio<<' '<<d.kneeDb<<' '<<d.attackMs<<' '<<d.releaseMs<<' '<<d.highPassHz<<' '<<d.lowPassHz<<' '<<number(d.mode)<<' '<<number(d.detector)<<' '<<number(d.source)<<' '<<number(d.trigger)<<' '<<d.enabled<<' '<<d.autoThreshold<<' '<<d.autoTiming<<'\n';}
 }
}
// Control-thread only. Direct field-by-field comparison matching state_detail::writeNonLive().
inline bool sameNonLiveState(const PluginConfig& a,const PluginConfig& b,bool includeDynamics=true){
 const auto& la=a.limiter;const auto& lb=b.limiter;
 if(la.enabled!=lb.enabled||la.thresholdDb!=lb.thresholdDb||la.ceilingDb!=lb.ceilingDb||la.releaseMs!=lb.releaseMs||la.lookaheadMs!=lb.lookaheadMs||la.channelLink!=lb.channelLink||la.mode!=lb.mode)return false;
 const auto& aa=a.advanced;const auto& ab=b.advanced;
 if(aa.linearPhaseTaps!=ab.linearPhaseTaps||aa.spectralFFT!=ab.spectralFFT||aa.character!=ab.character||aa.oversampling!=ab.oversampling||a.ditherBits!=b.ditherBits||aa.naturalPhaseTaps!=ab.naturalPhaseTaps)return false;
 const auto& qa=aa.spectral;const auto& qb=ab.spectral;
 if(qa.thresholdDb!=qb.thresholdDb||qa.rangeDb!=qb.rangeDb||qa.ratio!=qb.ratio||qa.attackMs!=qb.attackMs||qa.releaseMs!=qb.releaseMs||qa.lowHz!=qb.lowHz||qa.highHz!=qb.highHz||qa.tiltDbPerOct!=qb.tiltDbPerOct||qa.density!=qb.density||qa.stereoLink!=qb.stereoLink||qa.autoTiming!=qb.autoTiming||qa.autoThreshold!=qb.autoThreshold||qa.autoRange!=qb.autoRange||qa.externalSidechain!=qb.externalSidechain)return false;
 if(a.staticGainScale!=b.staticGainScale)return false;
 if(includeDynamics){
  for(std::size_t slot=0;slot<a.dynamics.size();++slot){
   if(a.dynamics[slot].has_value()!=b.dynamics[slot].has_value())return false;
   if(a.dynamics[slot]){
    const auto& da=*a.dynamics[slot];const auto& db=*b.dynamics[slot];
    if(da.type!=db.type||da.placement!=db.placement||da.frequency!=db.frequency||da.q!=db.q||da.rangeDb!=db.rangeDb||da.thresholdDb!=db.thresholdDb||da.ratio!=db.ratio||da.kneeDb!=db.kneeDb||da.attackMs!=db.attackMs||da.releaseMs!=db.releaseMs||da.highPassHz!=db.highPassHz||da.lowPassHz!=db.lowPassHz||da.mode!=db.mode||da.detector!=db.detector||da.source!=db.source||da.trigger!=db.trigger||da.enabled!=db.enabled||da.autoThreshold!=db.autoThreshold||da.autoTiming!=db.autoTiming)return false;
   }
  }
 }
 return true;
}
// Version 7 adds NEXT_BAND_ID and persistent band ids (inside SBEQ-BANDS 3); versions 1 through 6 remain readable, ids are assigned in slot order.
inline std::optional<std::string> encodePluginState(double fs,const PluginConfig& input){
 PluginConfig s=input;if(!dsp::assignBandIds(s.bands,s.nextBandId))return {}; // ids are always persisted, so decode then encode is stable
 if(!prepareEngine(fs,s))return {};
 const auto bands=dsp::encodeBandState(fs,s.bands);if(!bands)return {};
 using state_detail::number;
 std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(std::numeric_limits<double>::max_digits10);
 o<<"SBEQ-PLUGIN 7\nBANDS "<<std::quoted(*bands)<<'\n'<<"NEXT_BAND_ID "<<s.nextBandId<<'\n';
 const auto& g=s.output;o<<"OUTPUT "<<g.inputGainDb<<' '<<g.outputGainDb<<' '<<g.width<<' '<<g.balance<<' '<<g.invertPolarity<<' '<<g.bypass<<' '<<g.midGainDb<<' '<<g.sideGainDb<<' '<<g.autoGainDb<<' '<<g.swap<<'\n';
 state_detail::writeNonLive(o,s);
 o<<"END\n";return o.str();
}
inline constexpr std::size_t pluginStateByteLimit=65536;
inline std::optional<PluginConfig> decodePluginState(double fs,const std::string& bytes){
 if(bytes.size()>pluginStateByteLimit)return {};
 using namespace state_detail;
 std::istringstream i(bytes);i.imbue(std::locale::classic());int version=0;PluginConfig s;std::string bands;
 if(!word(i,"SBEQ-PLUGIN")||!(i>>version)||(version<1||version>7)||!word(i,"BANDS")||!(i>>std::quoted(bands)))return {};
 auto b=dsp::decodeBandState(fs,bands);if(!b)return {};s.bands=*b;
 if(version>=7){
  // Extract as signed first. Unsigned stream extraction accepts "-1" as UINT32_MAX.
  long long next;
  if(!word(i,"NEXT_BAND_ID")||!(i>>next)||next<=0||next>std::numeric_limits<std::uint32_t>::max())return {};
  s.nextBandId=static_cast<std::uint32_t>(next);
 }
 if(!dsp::assignBandIds(s.bands,s.nextBandId))return {};
 auto& g=s.output;if(!word(i,"OUTPUT")||!(i>>g.inputGainDb>>g.outputGainDb>>g.width>>g.balance)||!boolean(i,g.invertPolarity)||!boolean(i,g.bypass)||!(i>>g.midGainDb>>g.sideGainDb>>g.autoGainDb)||!boolean(i,g.swap))return {};
 auto& l=s.limiter;if(!word(i,"LIMITER")||!boolean(i,l.enabled)||!(i>>l.thresholdDb>>l.ceilingDb>>l.releaseMs>>l.lookaheadMs>>l.channelLink)||!enumeration(i,l.mode))return {};
 auto& a=s.advanced;if(!word(i,"ADVANCED")||!(i>>a.linearPhaseTaps>>a.spectralFFT)||!enumeration(i,a.character)||!(i>>a.oversampling>>s.ditherBits))return {};
 if(version>=2&&!(i>>a.naturalPhaseTaps))return {};
 auto& q=a.spectral;if(!word(i,"SPECTRAL")||!(i>>q.thresholdDb>>q.rangeDb>>q.ratio>>q.attackMs>>q.releaseMs>>q.lowHz>>q.highHz>>q.tiltDbPerOct))return {};
 if(version>=2&&!(i>>q.density))return {};
 if(version>=3&&!boolean(i,q.stereoLink))return {};
 if(version>=4&&!boolean(i,q.autoTiming))return {};
 if(version>=5&&(!boolean(i,q.autoThreshold)||!boolean(i,q.autoRange)))return {};
 if(version>=6&&!boolean(i,q.externalSidechain))return {};
 if(version>=2&&(!word(i,"EQ_SCALE")||!(i>>s.staticGainScale)))return {};
 for(;;){std::string tag;if(!(i>>tag))return {};if(tag=="END")break;if(tag!="DYNAMIC")return {};std::size_t slot;dsp::DynamicConfig d;
  if(!(i>>slot)||slot>=s.dynamics.size()||s.dynamics[slot]||!enumeration(i,d.type)||!enumeration(i,d.placement)||!(i>>d.frequency>>d.q>>d.rangeDb>>d.thresholdDb>>d.ratio>>d.kneeDb>>d.attackMs>>d.releaseMs>>d.highPassHz>>d.lowPassHz)||!enumeration(i,d.mode)||!enumeration(i,d.detector)||!enumeration(i,d.source)||!enumeration(i,d.trigger)||!boolean(i,d.enabled))return {};
  if(version>=2&&!boolean(i,d.autoThreshold))return {};
  if(version>=4&&!boolean(i,d.autoTiming))return {};
  s.dynamics[slot]=d;
 }
 i>>std::ws;if(!i.eof()||!prepareEngine(fs,s))return {};return s;
}
}

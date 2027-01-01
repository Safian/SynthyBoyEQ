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
 bool autoGainEnabled=false;
 int autoGainMode=0; // 0 = Estimated, 1 = Measured
 double staticGainScale=dsp::eq_parameters::scaleDefault;
 std::uint32_t nextBandId=1; // next persistent band id (BandConfig::id); only grows
};
// What a step of the history takes back (SnapshotHistory): each setting by itself, so that one which automation has moved since stays.
// Settings that are only valid together go together, and so does a band that is new, gone or another one.
struct StepFields {
 template<class T,class... M> static void field(T& now,const T& from,const T& to,M... members)noexcept{
  if(((from.*members!=to.*members)||...))((now.*members=from.*members),...);
 }
 template<class T,class Inner> static void slot(std::optional<T>& now,const std::optional<T>& from,const std::optional<T>& to,bool other,Inner inner)noexcept{
  if(from.has_value()!=to.has_value()||other)now=from;else if(now&&from)inner(*now,*from,*to);
 }
 static void keep(PluginConfig& now,const PluginConfig& moved,const PluginConfig& to)noexcept{restore(now,moved,to);}
 static void restore(PluginConfig& now,const PluginConfig& from,const PluginConfig& to)noexcept{
  using B=dsp::BandConfig;using D=dsp::DynamicConfig;using O=OutputConfig;using L=dsp::LimiterConfig;using A=AdvancedConfig;using S=dsp::SpectralConfig;using P=PluginConfig;
  for(std::size_t i=0;i<now.bands.size();++i){
   const bool other=from.bands[i]&&to.bands[i]&&from.bands[i]->id!=to.bands[i]->id;
   slot(now.bands[i],from.bands[i],to.bands[i],other,[](B& n,const B& f,const B& t){
    field(n,f,t,&B::type,&B::cutSlope,&B::tiltSlope,&B::brickwall);
    field(n,f,t,&B::placement);field(n,f,t,&B::frequency);field(n,f,t,&B::gain);field(n,f,t,&B::q);field(n,f,t,&B::enabled);
   });
   slot(now.dynamics[i],from.dynamics[i],to.dynamics[i],other,[](D& n,const D& f,const D& t){
    field(n,f,t,&D::highPassHz,&D::lowPassHz);
    field(n,f,t,&D::type);field(n,f,t,&D::placement);field(n,f,t,&D::frequency);field(n,f,t,&D::q);field(n,f,t,&D::rangeDb);field(n,f,t,&D::thresholdDb);
    field(n,f,t,&D::ratio);field(n,f,t,&D::kneeDb);field(n,f,t,&D::attackMs);field(n,f,t,&D::releaseMs);field(n,f,t,&D::staticGainDb);field(n,f,t,&D::slope);
    field(n,f,t,&D::stereoLink);field(n,f,t,&D::mode);field(n,f,t,&D::detector);field(n,f,t,&D::source);field(n,f,t,&D::trigger);field(n,f,t,&D::enabled);
    field(n,f,t,&D::autoThreshold);field(n,f,t,&D::autoTiming);
   });
  }
  const auto output=[&](auto member){field(now.output,from.output,to.output,member);};
  output(&O::inputGainDb);output(&O::outputGainDb);output(&O::width);output(&O::balance);output(&O::invertPolarity);output(&O::bypass);output(&O::midGainDb);
  output(&O::sideGainDb);output(&O::autoGainDb);output(&O::swap);output(&O::monitor);output(&O::delta);
  const auto limiter=[&](auto member){field(now.limiter,from.limiter,to.limiter,member);};
  limiter(&L::enabled);limiter(&L::thresholdDb);limiter(&L::ceilingDb);limiter(&L::releaseMs);limiter(&L::lookaheadMs);limiter(&L::channelLink);limiter(&L::mode);
  field(now.advanced,from.advanced,to.advanced,&A::linearPhaseTaps,&A::naturalPhaseTaps);field(now.advanced,from.advanced,to.advanced,&A::spectralFFT);
  field(now.advanced,from.advanced,to.advanced,&A::character,&A::oversampling);
  const auto spectral=[&](auto... members){field(now.advanced.spectral,from.advanced.spectral,to.advanced.spectral,members...);};
  spectral(&S::thresholdDb);spectral(&S::rangeDb);spectral(&S::ratio);spectral(&S::attackMs);spectral(&S::releaseMs);spectral(&S::lowHz,&S::highHz);
  spectral(&S::tiltDbPerOct);spectral(&S::density);spectral(&S::stereoLink);spectral(&S::autoTiming);spectral(&S::autoThreshold);spectral(&S::autoRange);
  spectral(&S::externalSidechain);spectral(&S::delta);spectral(&S::bypass);
  field(now,from,to,&P::ditherBits);field(now,from,to,&P::autoGainEnabled,&P::autoGainMode);field(now,from,to,&P::staticGainScale);
 }
};
// The state as an engine at this rate runs it: a frequency above its band goes to the top of it, and a band whose gain moves
// takes the nearest slope that has a moving form. The stored state keeps its own values.
inline void atRate(PluginConfig& c,double fs)noexcept{
 for(std::size_t i=0;i<c.bands.size();++i)if(auto& b=c.bands[i];b&&c.dynamics[i]&&c.dynamics[i]->enabled&&dsp::dynamicType(b->type)&&c.dynamics[i]->type==b->type)b->cutSlope=dsp::sectionSlope(b->type,b->cutSlope);
 for(auto& b:c.bands)if(b)b->frequency=dsp::usableFrequency(fs,b->frequency);
 for(auto& d:c.dynamics)if(d){d->frequency=dsp::usableFrequency(fs,d->frequency);d->highPassHz=dsp::usableFrequency(fs,d->highPassHz);d->lowPassHz=dsp::usableFrequency(fs,d->lowPassHz);}
}
// Staged initialization reuses canonical module validation. Never call on audio thread. With `latency` the limiter is padded so that the
// engine has exactly that delay; empty if it needs more.
inline std::unique_ptr<EQEngine> prepareEngine(double fs,const PluginConfig& stored,std::optional<std::size_t> latency={}){
 if(!dsp::validBandState(fs,stored.bands))return {};
 auto s=stored;atRate(s,fs);
 auto next=std::make_unique<EQEngine>();if(!next->prepare(fs)||!next->bands().setLinearDesignOnlyStopped(s.advanced.linearPhaseTaps!=0))return {};
 for(std::size_t i=0;i<s.bands.size();++i){if(s.bands[i]&&!next->bands().configure(i,*s.bands[i]))return {};if(s.dynamics[i]&&!next->configureDynamic(i,dsp::behindBand(*s.dynamics[i],s.bands[i],s.staticGainScale)))return {};}
 if(!next->configureGainScaleStopped(s.staticGainScale)||!next->configureOutput(s.output)||!next->configureDither(s.ditherBits)||!next->configureAdvanced(s.advanced))return {};
 if(latency){if(*latency<next->filterLatency())return {};*latency-=next->filterLatency();}
 return next->configureLimiter(s.limiter,latency)?std::move(next):nullptr;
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
 const auto& q=a.spectral;o<<"SPECTRAL "<<q.thresholdDb<<' '<<q.rangeDb<<' '<<q.ratio<<' '<<q.attackMs<<' '<<q.releaseMs<<' '<<q.lowHz<<' '<<q.highHz<<' '<<q.tiltDbPerOct<<' '<<q.density<<' '<<q.stereoLink<<' '<<q.autoTiming<<' '<<q.autoThreshold<<' '<<q.autoRange<<' '<<q.externalSidechain<<' '<<q.bypass<<'\n';
 o<<"EQ_SCALE "<<s.staticGainScale<<'\n';
 if(includeDynamics)for(std::size_t slot=0;slot<s.dynamics.size();++slot)if(s.dynamics[slot]){const auto& d=*s.dynamics[slot];o<<"DYNAMIC "<<slot<<' '<<number(d.type)<<' '<<number(d.placement)<<' '<<d.frequency<<' '<<d.q<<' '<<d.rangeDb<<' '<<d.thresholdDb<<' '<<d.ratio<<' '<<d.kneeDb<<' '<<d.attackMs<<' '<<d.releaseMs<<' '<<d.highPassHz<<' '<<d.lowPassHz<<' '<<number(d.mode)<<' '<<number(d.detector)<<' '<<number(d.source)<<' '<<number(d.trigger)<<' '<<d.enabled<<' '<<d.autoThreshold<<' '<<d.autoTiming<<' '<<d.stereoLink<<'\n';}
 }
}
// Control-thread only. Direct field-by-field comparison matching state_detail::writeNonLive().
inline bool sameNonLiveState(const PluginConfig& a,const PluginConfig& b,bool includeDynamics=true){
 const auto& la=a.limiter;const auto& lb=b.limiter;
 if(la.enabled!=lb.enabled||la.lookaheadMs!=lb.lookaheadMs||la.mode!=lb.mode)return false;
 if(la.thresholdDb!=lb.thresholdDb||la.ceilingDb!=lb.ceilingDb||la.releaseMs!=lb.releaseMs||la.channelLink!=lb.channelLink)return false;
 const auto& aa=a.advanced;const auto& ab=b.advanced;
 if(aa.linearPhaseTaps!=ab.linearPhaseTaps||aa.spectralFFT!=ab.spectralFFT||aa.character!=ab.character||aa.oversampling!=ab.oversampling||a.ditherBits!=b.ditherBits||aa.naturalPhaseTaps!=ab.naturalPhaseTaps)return false;
 const auto& qa=aa.spectral;const auto& qb=ab.spectral;
 if(qa.thresholdDb!=qb.thresholdDb||qa.rangeDb!=qb.rangeDb||qa.ratio!=qb.ratio||qa.attackMs!=qb.attackMs||qa.releaseMs!=qb.releaseMs||qa.lowHz!=qb.lowHz||qa.highHz!=qb.highHz||qa.tiltDbPerOct!=qb.tiltDbPerOct||qa.density!=qb.density||qa.stereoLink!=qb.stereoLink||qa.autoTiming!=qb.autoTiming||qa.autoThreshold!=qb.autoThreshold||qa.autoRange!=qb.autoRange||qa.externalSidechain!=qb.externalSidechain||(aa.spectralFFT&&(qa.bypass!=qb.bypass||qa.delta!=qb.delta)))return false;   // without the stage both have no effect
 if(a.staticGainScale!=b.staticGainScale)return false;
 if(includeDynamics){
  for(std::size_t slot=0;slot<a.dynamics.size();++slot){
   if(a.dynamics[slot].has_value()!=b.dynamics[slot].has_value())return false;
   if(a.dynamics[slot]){
    const auto& da=*a.dynamics[slot];const auto& db=*b.dynamics[slot];
    if(da.type!=db.type||da.placement!=db.placement||da.frequency!=db.frequency||da.q!=db.q||da.rangeDb!=db.rangeDb||da.thresholdDb!=db.thresholdDb||da.ratio!=db.ratio||da.kneeDb!=db.kneeDb||da.attackMs!=db.attackMs||da.releaseMs!=db.releaseMs||da.highPassHz!=db.highPassHz||da.lowPassHz!=db.lowPassHz||da.mode!=db.mode||da.detector!=db.detector||da.source!=db.source||da.trigger!=db.trigger||da.enabled!=db.enabled||da.autoThreshold!=db.autoThreshold||da.autoTiming!=db.autoTiming||da.stereoLink!=db.stereoLink)return false;
   }
  }
 }
 return true;
}
// One version is read and written. Bands without an id receive one in slot order.
inline std::optional<std::string> encodePluginState(double fs,const PluginConfig& input){
 PluginConfig s=input;if(!dsp::assignBandIds(s.bands,s.nextBandId))return {}; // ids are always persisted, so decode then encode is stable
 if(!prepareEngine(fs,s))return {};
 const auto bands=dsp::encodeBandState(fs,s.bands);if(!bands)return {};
 using state_detail::number;
 std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(std::numeric_limits<double>::max_digits10);
 o<<"SBEQ-PLUGIN 8\nBANDS "<<std::quoted(*bands)<<'\n'<<"NEXT_BAND_ID "<<s.nextBandId<<'\n';
 const auto& g=s.output;o<<"OUTPUT "<<g.inputGainDb<<' '<<g.outputGainDb<<' '<<g.width<<' '<<g.balance<<' '<<g.invertPolarity<<' '<<g.bypass<<' '<<g.midGainDb<<' '<<g.sideGainDb<<' '<<g.autoGainDb<<' '<<g.swap<<'\n';
 state_detail::writeNonLive(o,s);
 o<<"END\n";return o.str();
}
inline constexpr std::size_t pluginStateByteLimit=65536;
inline std::optional<PluginConfig> decodePluginState(double fs,const std::string& bytes){
 if(bytes.size()>pluginStateByteLimit)return {};
 using namespace state_detail;
 std::istringstream i(bytes);i.imbue(std::locale::classic());int version=0;PluginConfig s;std::string bands;
 if(!word(i,"SBEQ-PLUGIN")||!(i>>version)||version!=8||!word(i,"BANDS")||!(i>>std::quoted(bands)))return {};
 auto b=dsp::decodeBandState(fs,bands);if(!b)return {};s.bands=*b;
 {
  // Extract as signed first. Unsigned stream extraction accepts "-1" as UINT32_MAX.
  long long next;
  if(!word(i,"NEXT_BAND_ID")||!(i>>next)||next<=0||next>std::numeric_limits<std::uint32_t>::max())return {};
  s.nextBandId=static_cast<std::uint32_t>(next);
 }
 if(!dsp::assignBandIds(s.bands,s.nextBandId))return {};
 auto& g=s.output;if(!word(i,"OUTPUT")||!(i>>g.inputGainDb>>g.outputGainDb>>g.width>>g.balance)||!boolean(i,g.invertPolarity)||!boolean(i,g.bypass)||!(i>>g.midGainDb>>g.sideGainDb>>g.autoGainDb)||!boolean(i,g.swap))return {};
 auto& l=s.limiter;if(!word(i,"LIMITER")||!boolean(i,l.enabled)||!(i>>l.thresholdDb>>l.ceilingDb>>l.releaseMs>>l.lookaheadMs>>l.channelLink)||!enumeration(i,l.mode))return {};
 auto& a=s.advanced;if(!word(i,"ADVANCED")||!(i>>a.linearPhaseTaps>>a.spectralFFT)||!enumeration(i,a.character)||!(i>>a.oversampling>>s.ditherBits>>a.naturalPhaseTaps))return {};
 auto& q=a.spectral;if(!word(i,"SPECTRAL")||!(i>>q.thresholdDb>>q.rangeDb>>q.ratio>>q.attackMs>>q.releaseMs>>q.lowHz>>q.highHz>>q.tiltDbPerOct>>q.density)||!boolean(i,q.stereoLink)||!boolean(i,q.autoTiming)||!boolean(i,q.autoThreshold)||!boolean(i,q.autoRange)||!boolean(i,q.externalSidechain)||!boolean(i,q.bypass))return {};   // Delta is a way to listen and is not saved
 if(!word(i,"EQ_SCALE")||!(i>>s.staticGainScale))return {};
 for(;;){std::string tag;if(!(i>>tag))return {};if(tag=="END")break;if(tag!="DYNAMIC")return {};std::size_t slot;dsp::DynamicConfig d;
  if(!(i>>slot)||slot>=s.dynamics.size()||s.dynamics[slot]||!enumeration(i,d.type)||!enumeration(i,d.placement)||!(i>>d.frequency>>d.q>>d.rangeDb>>d.thresholdDb>>d.ratio>>d.kneeDb>>d.attackMs>>d.releaseMs>>d.highPassHz>>d.lowPassHz)||!enumeration(i,d.mode)||!enumeration(i,d.detector)||!enumeration(i,d.source)||!enumeration(i,d.trigger)||!boolean(i,d.enabled)||!boolean(i,d.autoThreshold)||!boolean(i,d.autoTiming)||!(i>>d.stereoLink))return {};
  s.dynamics[slot]=d;
 }
 i>>std::ws;if(!i.eof()||!prepareEngine(fs,s))return {};return s;
}
}

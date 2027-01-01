#pragma once
// Host parameters after the dynamic options: the advanced engine settings of PluginConfig (phase processing, spectral
// dynamics, character, oversampling, dither, gain scale, auto gain, stereo monitor / link, sidechain filters, fine slopes and brickwall).
// The rows live in AdvancedHostFields.def, the indices in params.lock. Pure functions: no SDK, no threads.
//
// Two classes of setting (role column of the .def):
//  - live (L): committed through PresetManager::commitLivePadded like every other edit (one transaction of the running engine);
//  - structural (S): change the processing latency (FIR taps, spectral FFT, character with oversampling). The host parameter holds the
//    REQUESTED value; the plugin applies it at prepare or while the transport is stopped (StoppedSwap.h) and reports the new latency to
//    the host with Plugin::setLatency (audioMasterIOChanged). `adv_state` shows Applied / Pending / Rejected. A limiter setting that
//    changes the latency waits the same way.
#include <SDKAdapter/HostActions.h>
#include <AutoGain/AutoGain.h>
#include <Oversampling/Oversampling.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string_view>
namespace synthyboy::mpc {
enum class AdvKind {Float,Int,Choice,Bool};
struct AdvField {AdvKind kind;std::string_view id,label,unit;float lo,hi,def;int decimals;char curve;std::string_view choices;char role;};
struct SlotField {AdvKind kind;std::string_view proxy,prefix,key,label,unit;float lo,hi,def;int decimals;char curve;std::string_view choices;};
enum AdvIndex:int {
#define ADV_PARAM(kind,e,...) e,
#define ADV_SLOT(...)
#include "AdvancedHostFields.def"
#undef ADV_PARAM
#undef ADV_SLOT
 AdvCount};
enum SlotIndex:int {
#define ADV_PARAM(...)
#define ADV_SLOT(kind,e,...) e,
#include "AdvancedHostFields.def"
#undef ADV_PARAM
#undef ADV_SLOT
 SlotCount};
inline constexpr AdvField advFields[]={
#define ADV_PARAM(kind,e,id,label,unit,lo,hi,def,dec,curve,choices,role) {AdvKind::kind,id,label,unit,float(lo),float(hi),float(def),dec,curve,choices,role},
#define ADV_SLOT(...)
#include "AdvancedHostFields.def"
#undef ADV_PARAM
#undef ADV_SLOT
};
inline constexpr SlotField slotFields[]={
#define ADV_PARAM(...)
#define ADV_SLOT(kind,e,proxy,prefix,key,label,unit,lo,hi,def,dec,curve,choices) {AdvKind::kind,proxy,prefix,key,label,unit,float(lo),float(hi),float(def),dec,curve,choices},
#include "AdvancedHostFields.def"
#undef ADV_PARAM
#undef ADV_SLOT
};
static_assert(std::size(advFields)==std::size_t(AdvCount)&&std::size(slotFields)==std::size_t(SlotCount));
inline constexpr int advBase=hostParamCount;   // first index after the per-slot extras
inline constexpr int advProxyBase=advBase+int(AdvCount);
inline constexpr int slotBase=advProxyBase+int(SlotCount);
inline constexpr int hostParamTotal=slotBase+int(dsp::eq_parameters::capacity)*int(SlotCount);   // the view block of HostView.h follows
inline constexpr int advIndex(AdvIndex i) noexcept {return advBase+int(i);}
inline constexpr int slotProxyIndex(SlotIndex f) noexcept {return advProxyBase+int(f);}
inline constexpr int slotHostIndex(std::size_t slot,SlotIndex f) noexcept {return slotBase+int(slot)*int(SlotCount)+int(f);}

inline int choiceCount(std::string_view s) noexcept {return s.empty()?0:1+int(std::count(s.begin(),s.end(),'|'));}
// The same mapping as mpc::Param::toPlain / toNormalised (framework/mpc_plugin.h), so the skin value text and the engine agree.
inline float plainOf(AdvKind k,float lo,float hi,int choices,char curve,float n) noexcept {
 n=std::clamp(n,0.f,1.f);
 switch(k){
  case AdvKind::Bool:return n>=.5f?1.f:0.f;
  case AdvKind::Choice:return choices<2?0.f:float(std::clamp(int(std::lround(n*float(choices-1))),0,choices-1));
  case AdvKind::Int:return std::round(lo+n*(hi-lo));
  case AdvKind::Float:break;
 }
 if(curve=='g'&&lo>0&&hi>0)return lo*std::pow(hi/lo,n);

 return lo+(hi-lo)*n;
}
inline float normOf(AdvKind k,float lo,float hi,int choices,char curve,float plain) noexcept {
 switch(k){
  case AdvKind::Bool:return plain>=.5f?1.f:0.f;
  case AdvKind::Choice:return choices<2?0.f:std::clamp(plain/float(choices-1),0.f,1.f);
  default:break;
 }
 if(hi==lo)return 0.f;
 plain=std::clamp(plain,std::min(lo,hi),std::max(lo,hi));
 if(k==AdvKind::Float&&curve=='g'&&lo>0&&hi>0)return std::clamp(std::log(plain/lo)/std::log(hi/lo),0.f,1.f);
 const float lin=(plain-lo)/(hi-lo);

 return std::clamp(lin,0.f,1.f);
}
inline float advPlain(AdvIndex i,float n) noexcept {const auto& f=advFields[i];return plainOf(f.kind,f.lo,f.hi,choiceCount(f.choices),f.curve,n);}
inline float advNorm(AdvIndex i,float plain) noexcept {const auto& f=advFields[i];return normOf(f.kind,f.lo,f.hi,choiceCount(f.choices),f.curve,plain);}
inline float slotPlain(SlotIndex i,float n) noexcept {const auto& f=slotFields[i];return plainOf(f.kind,f.lo,f.hi,choiceCount(f.choices),f.curve,n);}
inline float slotNorm(SlotIndex i,float plain) noexcept {const auto& f=slotFields[i];return normOf(f.kind,f.lo,f.hi,choiceCount(f.choices),f.curve,plain);}

using AdvValues=std::array<float,std::size_t(AdvCount)>;
using SlotExtras2=std::array<float,std::size_t(SlotCount)>;
using Extra2Values=std::array<SlotExtras2,dsp::eq_parameters::capacity>;
inline AdvValues advDefaults(){AdvValues v{};for(int i=0;i<AdvCount;++i)v[i]=advNorm(AdvIndex(i),advFields[i].def);return v;}
inline SlotExtras2 factoryExtras2(){SlotExtras2 e{};for(int f=0;f<SlotCount;++f)e[f]=slotNorm(SlotIndex(f),slotFields[f].def);return e;}
inline Extra2Values factoryExtras2All(){Extra2Values e{};for(auto& s:e)s=factoryExtras2();return e;}
// Only live parameters decide whether the worker has something to commit (structural, display and edge parameters are handled on their own).
inline bool advLiveDiffers(const AdvValues& a,const AdvValues& b) noexcept {for(int i=0;i<AdvCount;++i)if(advFields[i].role=='L'&&a[i]!=b[i])return true;return false;}
inline int advChoice(const AdvValues& v,AdvIndex i) noexcept {return int(advPlain(i,v[i]));}
inline bool advFlag(const AdvValues& v,AdvIndex i) noexcept {return v[i]>=.5f;}

// ---- structural settings (change latency)
using plugin::Structural;using plugin::structuralOf;using plugin::applyStructural;using plugin::fitStructural;
inline constexpr std::size_t phaseTapChoices[]={1023,4095,8191,16383};
inline constexpr std::size_t naturalTaps=129;   // the matched sections do the work; more taps gain nothing that can be heard
inline Structural structuralFrom(const AdvValues& v) noexcept {
 Structural s;
 const auto taps=phaseTapChoices[std::size_t(std::clamp(advChoice(v,PhaseQuality),0,3))];
 const int mode=advChoice(v,PhaseMode);
 if(mode==2)s.linearTaps=taps;else if(mode==1)s.naturalTaps=naturalTaps;
 if(advFlag(v,SpectralEnabled))s.spectralFft=std::size_t(512)<<std::clamp(advChoice(v,SpectralFft),0,4);
 s.character=dsp::CharacterMode(std::clamp(advChoice(v,OutCharacter),0,2));
 if(s.character!=dsp::CharacterMode::Clean)s.oversampling=1u<<std::clamp(advChoice(v,OutOversampling),0,2);   // nothing to oversample without a character
 return s;
}
// The host values of a state's structural settings. A choice without effect, such as the taps of Zero Latency or the oversampling of a
// clean output, stays as it is.
inline void encodeStructural(const plugin::AdvancedConfig& a,AdvValues& v) noexcept {
 v[PhaseMode]=advNorm(PhaseMode,a.linearPhaseTaps?2.f:a.naturalPhaseTaps?1.f:0.f);
 for(std::size_t i=0;i<std::size(phaseTapChoices);++i)if(phaseTapChoices[i]==a.linearPhaseTaps)v[PhaseQuality]=advNorm(PhaseQuality,float(i));
 v[SpectralEnabled]=a.spectralFFT?1.f:0.f;
 for(int i=0;i<5;++i)if(std::size_t(512)<<i==a.spectralFFT)v[SpectralFft]=advNorm(SpectralFft,float(i));
 v[OutCharacter]=advNorm(OutCharacter,float(int(a.character)));
 if(a.character!=dsp::CharacterMode::Clean)v[OutOversampling]=advNorm(OutOversampling,a.oversampling==4?2.f:a.oversampling==2?1.f:0.f);
}
// True when two sets of settings differ in something an edit changes: a live value, or a structural choice that has an effect.
inline bool advEditDiffers(const AdvValues& a,const AdvValues& b) noexcept {return advLiveDiffers(a,b)||structuralFrom(a)!=structuralFrom(b);}
// Latency of the advanced chain alone (SignalChain::latency()): delay of the phase mode + STFT size + oversampler of a non-clean character.
struct LatencyInfo {std::size_t total=0,phase=0,spectral=0,character=0,other=0;};
inline std::size_t phaseDelay(const plugin::AdvancedConfig& a){return a.linearPhaseTaps?a.linearPhaseTaps/2:a.naturalPhaseTaps?plugin::SignalChain::naturalDelay(a.naturalPhaseTaps):0;}
inline std::size_t advancedLatency(const plugin::AdvancedConfig& a){
 std::size_t n=phaseDelay(a);
 n+=a.spectralFFT;
 if(a.character!=dsp::CharacterMode::Clean)n+=dsp::Oversampling(a.oversampling).latency();
 return n;
}
// Fixed budget of the padded engine: only the stages that are on add delay. Equal to EQEngine::latency() of the same config.
inline std::size_t latencyBudget(double fs,const plugin::PluginConfig& c){return dsp::LookaheadLimiter::latencyFor(fs,c.limiter).value_or(0)+advancedLatency(c.advanced);}
inline LatencyInfo latencyBreakdown(const plugin::AdvancedConfig& a,std::size_t total){
 LatencyInfo i;i.total=total;i.phase=phaseDelay(a);i.spectral=a.spectralFFT;
 i.character=a.character!=dsp::CharacterMode::Clean?dsp::Oversampling(a.oversampling).latency():0;
 const auto sum=i.phase+i.spectral+i.character;i.other=total>sum?total-sum:0;
 return i;
}

// ---- live settings
inline bool applyAdvLive(plugin::PluginConfig& c,const AdvValues& v){
 c.staticGainScale=advPlain(OutGainScale,v[OutGainScale]);
 static constexpr int bits[]={0,16,24};
 c.ditherBits=bits[std::clamp(advChoice(v,OutDither),0,2)];
 auto& q=c.advanced.spectral;
 q.thresholdDb=advPlain(SpectralThreshold,v[SpectralThreshold]);q.rangeDb=advPlain(SpectralRange,v[SpectralRange]);
 q.density=advPlain(SpectralDensity,v[SpectralDensity])/100.;q.tiltDbPerOct=advPlain(SpectralTilt,v[SpectralTilt]);
 q.attackMs=advPlain(SpectralAttack,v[SpectralAttack]);q.releaseMs=advPlain(SpectralRelease,v[SpectralRelease]);
 q.autoTiming=advFlag(v,SpectralAutoTiming);q.autoThreshold=advFlag(v,SpectralAutoThreshold);q.autoRange=advFlag(v,SpectralAutoRange);q.stereoLink=advFlag(v,SpectralStereoLink);
 q.lowHz=advPlain(SpectralLow,v[SpectralLow]);q.highHz=std::max(q.lowHz,double(advPlain(SpectralHigh,v[SpectralHigh])));
 // Off works at once: the stage passes the sound unchanged until STOP takes it and its delay out.
 q.bypass=!advFlag(v,SpectralEnabled);q.delta=advFlag(v,SpectralDelta)&&!q.bypass;
 c.output.monitor=dsp::OutputMonitor(std::clamp(advChoice(v,StereoMonitor),0,4));
 return dsp::SpectralDynamics::validConfig(q);
}
// Reads the settings back from a canonical state (undo / redo / recall).
inline void encodeAdv(const plugin::PluginConfig& c,AdvValues& v) noexcept {
 encodeStructural(c.advanced,v);
 v[OutGainScale]=advNorm(OutGainScale,float(c.staticGainScale));
 v[OutDither]=advNorm(OutDither,c.ditherBits==16?1.f:c.ditherBits==24?2.f:0.f);
 const auto& q=c.advanced.spectral;
 v[SpectralThreshold]=advNorm(SpectralThreshold,float(q.thresholdDb));v[SpectralRange]=advNorm(SpectralRange,float(q.rangeDb));
 v[SpectralDensity]=advNorm(SpectralDensity,float(q.density*100.));v[SpectralTilt]=advNorm(SpectralTilt,float(q.tiltDbPerOct));
 v[SpectralAttack]=advNorm(SpectralAttack,float(q.attackMs));v[SpectralRelease]=advNorm(SpectralRelease,float(q.releaseMs));
 v[SpectralAutoTiming]=q.autoTiming?1.f:0.f;v[SpectralAutoThreshold]=q.autoThreshold?1.f:0.f;v[SpectralAutoRange]=q.autoRange?1.f:0.f;v[SpectralStereoLink]=q.stereoLink?1.f:0.f;
 v[SpectralLow]=advNorm(SpectralLow,float(q.lowHz));v[SpectralHigh]=advNorm(SpectralHigh,float(q.highHz));v[SpectralDelta]=q.delta?1.f:0.f;
 v[StereoMonitor]=advNorm(StereoMonitor,float(int(c.output.monitor)));
 v[OutAutoGain]=c.autoGainEnabled?1.f:0.f;
 v[OutAutoGainMode]=advNorm(OutAutoGainMode,float(c.autoGainMode));
 v[OutAutoGainDb]=advNorm(OutAutoGainDb,float(c.output.autoGainDb));
}
// Estimated auto gain: the loudness change of the static EQ (AutoGain module, equal uncorrelated power per log-frequency interval).
inline std::optional<double> estimateAutoGain(const plugin::PluginConfig& c,double fs){
 auto owner=std::make_unique<dsp::ParametricEQ>();   // ~100 KB: heap, not the stack of the caller (prepare may run on a 1 MB audio-thread stack)
 auto& eq=*owner;
 if(!eq.prepare(fs)||!eq.setLinearDesignOnlyStopped(c.advanced.linearPhaseTaps!=0))return {};
 for(std::size_t i=0;i<c.bands.size();++i)if(c.bands[i]&&!eq.configure(i,*c.bands[i]))return {};
 if(!eq.setGainScaleStopped(c.staticGainScale))return {};
 return dsp::estimatedAutoGain(eq,fs);
}
// Auto gain compensation of the output stage: off = 0 dB, Estimated = from the EQ response, Measured = the last captured value.
inline double estimatedCompensation(const plugin::PluginConfig& c,double fs){const auto e=estimateAutoGain(c,fs);return e?dsp::clampCompensation(*e):0.;}
inline bool applyAutoGain(plugin::PluginConfig& c,const AdvValues& v,double fs,double measuredDb){
 c.autoGainEnabled=advFlag(v,OutAutoGain);
 c.autoGainMode=std::clamp(advChoice(v,OutAutoGainMode),0,1);
 if(!c.autoGainEnabled){c.output.autoGainDb=0;return true;}
 if(c.autoGainMode==1){c.output.autoGainDb=dsp::clampCompensation(measuredDb);return true;}
 c.output.autoGainDb=estimatedCompensation(c,fs);return true;
}

// ---- per-slot extras: fine slope, brickwall, detector filters
inline double fineSlope(int index) noexcept {return 6.+3.*double(index-1);}

// Applies slope (Q, 3 dB/oct grid, brickwall) and the sidechain filters to the canonical config. Call after applyDynamicHost and applyStructural.
// A fine / brickwall request needs the linear-phase design: in another phase mode the slope falls back to the nearest
// supported IIR step (6 dB/oct for cuts/shelves, 12 dB/oct for bell/bandpass) and brickwall to the plain slope,
// and the request stays in the host parameters (pending until the phase mode is Linear).
inline bool applyExtraHost2(plugin::PluginConfig& c,const ExtraHostValues& extras,const Extra2Values& extras2){
 const bool linear=c.advanced.linearPhaseTaps!=0;
 if(!applyExtraHost(c,extras))return false;
 for(std::size_t slot=0;slot<c.bands.size();++slot){
  if(!c.bands[slot])continue;
  auto& b=*c.bands[slot];const auto& e=extras2[slot];
  b.tiltSlope=slotPlain(FlatTiltSlope,e[FlatTiltSlope]);
  if(dsp::supportsSlope(b.type)){
   const int fine=int(slotPlain(CutSlopeFine,e[CutSlopeFine]));
   b.brickwall=isCut(b)&&e[CutMode]>=.5f&&linear;
   // Keep the requested slope under Brickwall so undo and recall restore it.
   b.cutSlope=fine==0?0.:linear?fineSlope(fine):dsp::sectionSlope(b.type,fineSlope(fine));
  }
  if(c.dynamics[slot]){
   auto& d=*c.dynamics[slot];
   const double hp=slotPlain(ScHpf,e[ScHpf]),lp=slotPlain(ScLpf,e[ScLpf]);
   d.highPassHz=hp<=slotFields[ScHpf].lo*1.001?0.:hp;
   d.lowPassHz=lp>=slotFields[ScLpf].hi*.999?0.:lp;
  }
 }
 return true;
}
// True while a band asks for a brickwall or a slope off the supported IIR grid that the applied (non linear-phase) design cannot realise.
inline bool slopeRequestPending(const plugin::PluginConfig& c,const Extra2Values& extras2) noexcept {
 if(c.advanced.linearPhaseTaps)return false;
 for(std::size_t slot=0;slot<c.bands.size();++slot){
  if(!c.bands[slot])continue;
  const auto& b=*c.bands[slot];
  if(!dsp::supportsSlope(b.type))continue;
  const auto& e=extras2[slot];
  if(isCut(b)&&e[CutMode]>=.5f)return true;
  const int fine=int(slotPlain(CutSlopeFine,e[CutSlopeFine]));
  if(fine>0&&dsp::sectionSlope(b.type,fineSlope(fine))!=fineSlope(fine))return true;
 }
 return false;
}
inline void encodeExtras2(const plugin::PluginConfig& c,Extra2Values& e2) noexcept {
 for(std::size_t slot=0;slot<c.bands.size();++slot){
  if(!c.bands[slot])continue;
  const auto& b=*c.bands[slot];
  e2[slot][FlatTiltSlope]=slotNorm(FlatTiltSlope,float(b.tiltSlope));
  if(dsp::supportsSlope(b.type)){
   e2[slot][CutMode]=isCut(b)&&b.brickwall?1.f:0.f;
   e2[slot][CutSlopeFine]=slotNorm(CutSlopeFine,b.cutSlope<=0?0.f:float(std::clamp(int(std::lround((b.cutSlope-6.)/3.))+1,1,31)));
  }
  if(c.dynamics[slot]){
   const auto& d=*c.dynamics[slot];
   e2[slot][ScHpf]=d.highPassHz>0?slotNorm(ScHpf,float(d.highPassHz)):0.f;
   e2[slot][ScLpf]=d.lowPassHz>0?slotNorm(ScLpf,float(d.lowPassHz)):1.f;
  }
 }
}

// ---- Link L+R: an edit of one half of a split pair is copied to the other half
// A partner has the opposite routing of a pair (Left/Right or Mid/Side) and equal type, frequency, gain, Q and enabled flag BEFORE the edit.
inline bool mirrorLinked(BandHostValues& values,const BandHostValues& before) noexcept {
 constexpr std::size_t fields=plugin::bandFieldCount;
 std::size_t placement=fields;
 for(std::size_t f=0;f<fields;++f)if(plugin::bandFields[f].field==plugin::BandParameter::Placement)placement=f;
 if(placement==fields)return false;
 std::optional<std::size_t> changed;
 for(std::size_t s=0;s<values.size();++s)if(values[s]!=before[s]){if(changed)return false;changed=s;}
 if(!changed)return false;
 const auto s=*changed;
 const auto isPair=[&](float a,float b){const auto x=std::lround(a*4),y=std::lround(b*4);return (x==1&&y==2)||(x==2&&y==1)||(x==3&&y==4)||(x==4&&y==3);};   // Left/Right, Mid/Side
 if(values[s][placement]!=before[s][placement])return false;
 for(std::size_t j=0;j<values.size();++j){
  if(j==s||!isPair(before[s][placement],before[j][placement]))continue;
  bool same=true;for(std::size_t f=0;f<fields;++f)if(f!=placement&&before[j][f]!=before[s][f])same=false;
  if(!same)continue;
  for(std::size_t f=0;f<fields;++f)if(f!=placement)values[j][f]=values[s][f];
  return true;
 }
 return false;
}
}

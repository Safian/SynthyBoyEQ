#pragma once
// Host parameters after the dynamic options: the advanced engine settings of PluginConfig (phase processing, spectral
// dynamics, character, oversampling, dither, gain scale, auto gain, stereo monitor / link, sidechain filters, fine slopes and brickwall).
// Append only; the rows live in AdvancedHostFields.def, the indices in params.lock. Pure functions: no SDK, no threads.
//
// Two classes of setting (role column of the .def):
//  - live (L): committed through PresetManager::commitLivePadded like every other edit (a warmed rebuild and crossfade at the same latency);
//  - structural (S): change the processing latency (FIR taps, spectral FFT, character with oversampling). The host parameter holds the
//    REQUESTED value; the plugin applies it at prepare or while the transport is stopped (StoppedSwap.h) and reports the new latency to
//    the host with Plugin::setLatency (audioMasterIOChanged). `adv_state` shows Applied / Pending / Rejected.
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
// Keep the first four fields in their existing interleaved index block.
inline constexpr int legacySlotCount=FlatTiltSlope;
inline constexpr int slotBase=advProxyBase+legacySlotCount;
inline constexpr int hostParamTotal=slotBase+int(dsp::eq_parameters::capacity)*legacySlotCount;
inline constexpr int appendedSlotBase=655;   // immediately after ViewList in the original host table
inline constexpr int completeHostParamTotal=appendedSlotBase+int(dsp::eq_parameters::capacity)+1;
inline constexpr int advIndex(AdvIndex i) noexcept {return advBase+int(i);}
inline constexpr int slotProxyIndex(SlotIndex f) noexcept {return f==FlatTiltSlope?appendedSlotBase:advProxyBase+int(f);}
inline constexpr int slotHostIndex(std::size_t slot,SlotIndex f) noexcept {
 return f==FlatTiltSlope?appendedSlotBase+1+int(slot):slotBase+int(slot)*legacySlotCount+int(f);
}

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
 if(curve=='s')return lo+(hi-lo)*std::pow(n,1.f/.4f);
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
 if(k==AdvKind::Float&&curve=='s')return std::clamp(std::pow(lin,.4f),0.f,1.f);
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
struct Structural {
 std::size_t linearTaps=0,naturalTaps=0,spectralFft=0;dsp::CharacterMode character=dsp::CharacterMode::Clean;unsigned oversampling=1;
 bool operator==(const Structural& o) const noexcept {return linearTaps==o.linearTaps&&naturalTaps==o.naturalTaps&&spectralFft==o.spectralFft&&character==o.character&&oversampling==o.oversampling;}
 bool operator!=(const Structural& o) const noexcept {return !(*this==o);}
};
inline constexpr std::size_t phaseTapChoices[]={255,511,1023,2047};
inline Structural structuralFrom(const AdvValues& v) noexcept {
 Structural s;
 const auto taps=phaseTapChoices[std::size_t(std::clamp(advChoice(v,PhaseQuality),0,3))];
 const int mode=advChoice(v,PhaseMode);
 if(mode==2)s.linearTaps=taps;else if(mode==1)s.naturalTaps=taps;
 if(advFlag(v,SpectralEnabled))s.spectralFft=std::size_t(512)<<std::clamp(advChoice(v,SpectralFft),0,4);
 s.character=dsp::CharacterMode(std::clamp(advChoice(v,OutCharacter),0,2));
 s.oversampling=1u<<std::clamp(advChoice(v,OutOversampling),0,2);
 return s;
}
inline Structural structuralOf(const plugin::AdvancedConfig& a) noexcept {return {a.linearPhaseTaps,a.naturalPhaseTaps,a.spectralFFT,a.character,a.oversampling};}
inline void applyStructural(plugin::AdvancedConfig& a,const Structural& s) noexcept {
 a.linearPhaseTaps=s.linearTaps;a.naturalPhaseTaps=s.naturalTaps;a.spectralFFT=s.spectralFft;a.character=s.character;a.oversampling=s.oversampling;
}
// Latency of the advanced chain alone (SignalChain::latency()): FIR centre delay + STFT size + oversampler of a non-clean character.
struct LatencyInfo {std::size_t total=0,phase=0,spectral=0,character=0,other=0;};
inline std::size_t advancedLatency(const plugin::AdvancedConfig& a){
 std::size_t n=a.linearPhaseTaps?a.linearPhaseTaps/2:0;
 n+=a.spectralFFT;
 if(a.character!=dsp::CharacterMode::Clean)n+=dsp::Oversampling(a.oversampling).latency();
 return n;
}
// Fixed budget of the padded engine: the reserved limiter latency plus the advanced chain. Equal to EQEngine::latency() with the maximum limiter.
inline std::size_t latencyBudget(double fs,const plugin::AdvancedConfig& a){return limiterLatencyBudget(fs)+advancedLatency(a);}
inline LatencyInfo latencyBreakdown(const plugin::AdvancedConfig& a,std::size_t total){
 LatencyInfo i;i.total=total;i.phase=a.linearPhaseTaps?a.linearPhaseTaps/2:0;i.spectral=a.spectralFFT;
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
 c.output.monitor=dsp::OutputMonitor(std::clamp(advChoice(v,StereoMonitor),0,4));
 return dsp::SpectralDynamics::validConfig(q);
}
// Reads the live settings back from a canonical state (undo / redo / recall). Structural entries stay the requested values.
inline void encodeAdvLive(const plugin::PluginConfig& c,AdvValues& v) noexcept {
 v[OutGainScale]=advNorm(OutGainScale,float(c.staticGainScale));
 v[OutDither]=advNorm(OutDither,c.ditherBits==16?1.f:c.ditherBits==24?2.f:0.f);
 const auto& q=c.advanced.spectral;
 v[SpectralThreshold]=advNorm(SpectralThreshold,float(q.thresholdDb));v[SpectralRange]=advNorm(SpectralRange,float(q.rangeDb));
 v[SpectralDensity]=advNorm(SpectralDensity,float(q.density*100.));v[SpectralTilt]=advNorm(SpectralTilt,float(q.tiltDbPerOct));
 v[SpectralAttack]=advNorm(SpectralAttack,float(q.attackMs));v[SpectralRelease]=advNorm(SpectralRelease,float(q.releaseMs));
 v[SpectralAutoTiming]=q.autoTiming?1.f:0.f;v[SpectralAutoThreshold]=q.autoThreshold?1.f:0.f;v[SpectralAutoRange]=q.autoRange?1.f:0.f;v[SpectralStereoLink]=q.stereoLink?1.f:0.f;
 v[StereoMonitor]=advNorm(StereoMonitor,float(int(c.output.monitor)));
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
inline bool applyAutoGain(plugin::PluginConfig& c,const AdvValues& v,double fs,double measuredDb){
 if(!advFlag(v,OutAutoGain)){c.output.autoGainDb=0;return true;}
 if(advChoice(v,OutAutoGainMode)==1){c.output.autoGainDb=dsp::clampCompensation(measuredDb);return true;}
 const auto e=estimateAutoGain(c,fs);
 c.output.autoGainDb=e?dsp::clampCompensation(*e):0.;return true;
}

// ---- per-slot extras: fine slope, brickwall, detector filters
inline double fineSlope(int index) noexcept {return 6.+3.*double(index-1);}
// Applies slope (Q, 3 dB/oct grid, brickwall) and the sidechain filters to the canonical config. Call after applyDynamicHost.
// A fine / brickwall request needs the stopped linear-phase design (c.advanced.linearPhaseTaps): without it the slope falls back to the nearest
// 6 dB/oct step and brickwall to the plain slope, and the request stays in the host parameters (pending until the phase mode is applied).
inline bool applyExtraHost2(plugin::PluginConfig& c,const ExtraHostValues& extras,const Extra2Values& extras2){
 const bool linear=c.advanced.linearPhaseTaps!=0;
 if(!applyExtraHost(c,extras))return false;
 for(std::size_t slot=0;slot<c.bands.size();++slot){
  if(!c.bands[slot])continue;
  auto& b=*c.bands[slot];const auto& e=extras2[slot];
  b.tiltSlope=slotPlain(FlatTiltSlope,e[FlatTiltSlope]);
  if(isCut(b)){
   const int fine=int(slotPlain(CutSlopeFine,e[CutSlopeFine]));
   b.brickwall=e[CutMode]>=.5f&&linear&&b.placement==dsp::Placement::Stereo;
   // Keep the requested slope under Brickwall so undo and recall restore it.
   if(fine==0)b.cutSlope=0.;
   else{
    double s=fineSlope(fine);
    if(!linear)s=std::clamp(std::floor(s/6.+.5)*6.,6.,96.);
    b.cutSlope=s;
   }
  }
  if(c.dynamics[slot]){
   auto& d=*c.dynamics[slot];
   const double hp=slotPlain(ScHpf,e[ScHpf]),lp=slotPlain(ScLpf,e[ScLpf]);
   d.highPassHz=hp<=slotFields[ScHpf].lo*1.001?0.:hp;
   d.lowPassHz=lp>=slotFields[ScLpf].hi*.999?0.:lp;
   if(d.highPassHz>0&&d.lowPassHz>0&&d.highPassHz>=d.lowPassHz)d.lowPassHz=0;   // an inverted pair switches the LPF off
  }
 }
 return true;
}
// True while a cut band asks for a brickwall or a slope off the 6 dB/oct grid that the applied (non linear-phase) design cannot realise.
inline bool slopeRequestPending(const plugin::PluginConfig& c,const Extra2Values& extras2) noexcept {
 if(c.advanced.linearPhaseTaps)return false;
 for(std::size_t slot=0;slot<c.bands.size();++slot){
  if(!c.bands[slot]||!isCut(*c.bands[slot]))continue;
  const auto& e=extras2[slot];
  const int fine=int(slotPlain(CutSlopeFine,e[CutSlopeFine]));
  if(e[CutMode]>=.5f||(fine>0&&std::fmod(fineSlope(fine),6.)!=0.))return true;
 }
 return false;
}
inline void encodeExtras2(const plugin::PluginConfig& c,Extra2Values& e2) noexcept {
 for(std::size_t slot=0;slot<c.bands.size();++slot){
  if(!c.bands[slot])continue;
  const auto& b=*c.bands[slot];
  e2[slot][FlatTiltSlope]=slotNorm(FlatTiltSlope,float(b.tiltSlope));
  if(isCut(b)){
   e2[slot][CutMode]=b.brickwall?1.f:0.f;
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

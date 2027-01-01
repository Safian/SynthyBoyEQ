#pragma once
// The host-value bank: everything the control worker keeps in step with the host parameters, and the slot operations on it
// (add / delete / duplicate / split). Split out of HostActions.h so the per-slot extras of HostAdvanced.h travel with the band.
#include <SDKAdapter/HostAdvanced.h>
#include <vector>
namespace synthyboy::mpc {
using DynamicStereoLinkValues=std::array<float,dsp::eq_parameters::capacity>;
constexpr DynamicStereoLinkValues factoryDynamicStereoLinks() noexcept {
 DynamicStereoLinkValues v{};
 for(auto& x:v)x=1.f;
 return v;
}
struct HostSnapshot {
 BandHostValues bands{};PageHostValues pages{};DynamicHostValues dynamics{};LimiterHostValues limiter{};ExtraHostValues extras{};bool mono=false;
 Extra2Values extras2{};AdvValues adv{};
 float outDelta=0.f;
 DynamicStereoLinkValues dynamicStereoLinks=factoryDynamicStereoLinks();
};
inline void applyDynamicStereoLinks(plugin::PluginConfig& c,const DynamicStereoLinkValues& links) noexcept {
 for(std::size_t s=0;s<c.dynamics.size();++s)if(c.dynamics[s])c.dynamics[s]->stereoLink=std::clamp(double(links[s])*100.,0.,100.);
}
// Re-encode the canonical state after undo / redo / A/B recall / mono. A slot whose host values already decode to the
// state band is left untouched (the factory defaults are encoded at 48 kHz and must not move at other rates).
inline void encodeBands(const plugin::PluginConfig& s,HostSnapshot& h){
 for(std::size_t slot=0;slot<h.bands.size();++slot){
  if(!s.bands[slot])continue;
  const auto& b=*s.bands[slot];
  const auto cur=BandBinding::decode(b,h.bands[slot]);
  const bool same=cur&&cur->type==b.type&&cur->placement==b.placement&&cur->frequency==b.frequency&&cur->gain==b.gain&&cur->q==b.q&&cur->enabled==b.enabled;
  if(!same)for(std::size_t f=0;f<plugin::bandFieldCount;++f)if(auto n=BandBinding::read(b,plugin::bandFields[f].field))h.bands[slot][f]=float(*n);
  if(s.dynamics[slot]){
   for(std::size_t f=0;f<dynamicFieldCount;++f)if(auto n=PageBinding::readConfig(s,pageHostFields[f].owner,pageHostFields[f].key,slot))h.dynamics[slot][f]=float(*n);
   for(std::size_t f=0;f<extraFieldCount;++f)if(auto n=PageBinding::readConfig(s,extraFields[f].owner,extraFields[f].key,slot))h.extras[slot][f]=float(*n);
   h.dynamicStereoLinks[slot]=float(std::clamp(s.dynamics[slot]->stereoLink/100.,0.,1.));
  }
 }
 encodeExtras2(s,h.extras2);
}
inline void encodeState(const plugin::PluginConfig& s,HostSnapshot& h){
 encodeBands(s,h);
 for(std::size_t i=0;i<h.pages.size();++i){
  const auto& f=pageHostFields[i];
  if(auto n=PageBinding::readConfig(s,f.owner,f.key,pageSlot(f)))if(std::abs(*n-h.pages[i])>1e-6)h.pages[i]=float(*n);
 }
 for(std::size_t i=0;i<h.limiter.size();++i){
  const auto& f=limiterHostFields[i];
  if(auto n=PageBinding::readConfig(s,f.owner,f.key))if(std::abs(*n-h.limiter[i])>1e-6)h.limiter[i]=float(*n);
 }
 h.mono=PageBinding::readConfig(s,"StereoWidth","mono").value_or(0.)>=.5;
 encodeAdv(s,h.adv);
}
// ---- slot operations on the host-value bank (the same representation the graph edits stage against)
struct HostBank {BandHostValues bands{};DynamicHostValues dynamics{};ExtraHostValues extras{};Extra2Values extras2{};DynamicStereoLinkValues dynamicStereoLinks=factoryDynamicStereoLinks();};
struct HostFactory {BandBinding::NormalizedBand band{};std::array<float,dynamicFieldCount> dynamic{};std::array<float,extraFieldCount> extra{};SlotExtras2 extra2{};float dynamicStereoLink=1.f;};
// The factory of one slot: its logical band (SlotDefaults.h) and the shared page/extras defaults.
inline HostFactory hostFactory(std::size_t slot=0){
 HostFactory f;
 const auto defaults=slotDefaultBand(slot);
 for(std::size_t i=0;i<f.band.size();++i)f.band[i]=float(BandBinding::read(defaults,plugin::bandFields[i].field).value_or(0.));
 const auto d=pageHostDefaults();
 for(std::size_t i=0;i<f.dynamic.size();++i)f.dynamic[i]=float(PageBinding::readConfig(d,pageHostFields[i].owner,pageHostFields[i].key,0).value_or(0.));
 f.extra=factoryExtras();
 f.extra2=factoryExtras2();
 return f;
}
inline bool hostVacant(const HostBank& b,std::size_t slot) noexcept {
 const auto f=hostFactory(slot);
 return b.bands[slot]==f.band&&b.dynamics[slot]==f.dynamic&&b.extras[slot]==f.extra&&b.extras2[slot]==f.extra2&&b.dynamicStereoLinks[slot]==f.dynamicStereoLink;
}
inline std::optional<std::size_t> hostFirstVacant(const HostBank& b) noexcept {
 for(std::size_t s=0;s<b.bands.size();++s)if(hostVacant(b,s))return s;
 return {};
}
inline void hostSetFactory(HostBank& b,std::size_t slot,const HostFactory& f) noexcept {b.bands[slot]=f.band;b.dynamics[slot]=f.dynamic;b.extras[slot]=f.extra;b.extras2[slot]=f.extra2;b.dynamicStereoLinks[slot]=f.dynamicStereoLink;}
inline void hostCopySlot(HostBank& b,std::size_t to,std::size_t from) noexcept {b.bands[to]=b.bands[from];b.dynamics[to]=b.dynamics[from];b.extras[to]=b.extras[from];b.extras2[to]=b.extras2[from];b.dynamicStereoLinks[to]=b.dynamicStereoLinks[from];}
inline std::size_t hostVacancies(const HostBank& b) noexcept {std::size_t n=0;for(std::size_t s=0;s<b.bands.size();++s)n+=hostVacant(b,s);return n;}
// A sketch adds its bands in the free slots; every other band stays. The fit is made for a gain scale of 100 %.
struct SketchedBank {HostBank bank;std::uint32_t slots=0;std::size_t first=0;};
inline std::optional<SketchedBank> hostSketchBank(const HostBank& accepted,const std::vector<dsp::BandConfig>& fitted,double gainScale=dsp::eq_parameters::scaleDefault){
 using namespace dsp::eq_parameters;
 if(fitted.empty()||fitted.size()>hostVacancies(accepted)||gainScale==0)return {};
 SketchedBank out{accepted};
 for(auto band:fitted){
  const auto slot=*hostFirstVacant(out.bank);
  band.enabled=true;band.gain=std::clamp(band.gain*100./gainScale,gainMin,gainMax);
  hostSetFactory(out.bank,slot,hostFactory(slot));
  for(std::size_t f=0;f<plugin::bandFieldCount;++f){
   const auto n=BandBinding::read(band,plugin::bandFields[f].field);
   if(!n)return {};
   out.bank.bands[slot][f]=float(*n);
  }
  if(hostVacant(out.bank,slot))return {};
  if(!out.slots)out.first=slot;
  out.slots|=1u<<slot;
 }
 return out;
}
// The level the static bands give at hz, both channels averaged: what a sketched curve is compared with.
inline std::optional<double> staticResponseDb(const plugin::PluginConfig& c,double fs,double hz){
 using EQ=dsp::ParametricEQ;
 const bool linear=c.advanced.linearPhaseTaps!=0,phaseMode=linear||c.advanced.naturalPhaseTaps!=0;
 EQ::Response total;
 for(const auto& b:c.bands)if(b&&b->enabled){
  EQ::PreparedBand plan;
  if(!EQ::prepareBand(fs,*b,plan,c.staticGainScale,linear))return {};
  total=EQ::cascadeResponse(total,phaseMode?EQ::phaseModeResponse(plan,hz,linear):EQ::preparedResponse(plan,hz),b->placement);
 }
 return 10*std::log10(std::max(1e-30,(std::norm(total.ll)+std::norm(total.lr)+std::norm(total.rl)+std::norm(total.rr))/2));
}
// New enabled bell at 1 kHz / 0 dB in the first vacant slot (the slot's logical type is replaced by a bell: an added band is a bell).
inline std::optional<std::size_t> hostAddBand(HostBank& b){
 auto slot=hostFirstVacant(b);if(!slot)return {};
 dsp::BandConfig bell;bell.frequency=1000;bell.gain=0;bell.enabled=true;
 hostSetFactory(b,*slot,hostFactory(*slot));
 for(std::size_t f=0;f<plugin::bandFieldCount;++f){const auto n=BandBinding::read(bell,plugin::bandFields[f].field);if(!n)return {};b.bands[*slot][f]=float(*n);}
 return slot;
}
inline bool hostEraseBand(HostBank& b,std::size_t slot){
 if(slot>=b.bands.size())return false;
 hostSetFactory(b,slot,hostFactory(slot));return true;
}
inline std::optional<std::size_t> hostDuplicateBand(HostBank& b,std::size_t slot){
 if(slot>=b.bands.size()||hostVacant(b,slot))return {};
 auto to=hostFirstVacant(b);if(!to)return {};
 hostCopySlot(b,*to,slot);return to;
}
// Stereo band -> two bands (L/R or M/S) in the slot and the first vacant slot; a dynamic band is not split.
inline std::optional<std::size_t> hostSplitBand(HostBank& b,std::size_t slot,bool midSide){
 if(slot>=b.bands.size()||hostVacant(b,slot)||b.dynamics[slot][dynamicFieldCount-1]>=.5f)return {};
 const auto source=BandBinding::decode(dsp::BandConfig{},b.bands[slot]);if(!source)return {};
 const auto pair=dsp::splitStereoBand(*source,midSide);auto to=hostFirstVacant(b);if(!pair||!to)return {};
 const std::array<std::size_t,2> slots{slot,*to};
 for(std::size_t i=0;i<2;++i)for(std::size_t field=0;field<plugin::bandFieldCount;++field){
  const auto n=BandBinding::read((*pair)[i],plugin::bandFields[field].field);if(!n)return {};
  b.bands[slots[i]][field]=float(*n);
 }
 b.dynamics[*to]=b.dynamics[slot];b.extras[*to]=b.extras[slot];b.extras2[*to]=b.extras2[slot];return to;
}
}

#pragma once
#include <SDKAdapter/PageBinding.h>
#include <ParameterRegistry/ParameterRegistry.h>
#include <array>
namespace synthyboy::mpc {
struct PageHostField {std::string_view tab,owner,key,label;};
inline constexpr PageHostField pageHostFields[]={
#define PAGE_HOST_FIELD(tab,owner,key,label) {#tab,owner,key,label},
#include "PageHostFields.def"
#undef PAGE_HOST_FIELD
};
inline constexpr std::size_t pageHostCount=sizeof(pageHostFields)/sizeof(pageHostFields[0]);
// Host parameter 0 is reserved and harmless: the host nudges parameter 0 to 1 and back on every
// prepare and every STOP (Open MPC SDK-PORTING.md / NOTES.md). Everything else follows.
inline constexpr int reservedHostParams=1;
inline constexpr int bandHostIndex(std::size_t slot,std::size_t field) noexcept {return reservedHostParams+int(slot*plugin::bandFieldCount+field);}
inline constexpr std::size_t pageHostBase=std::size_t(reservedHostParams)+dsp::eq_parameters::capacity*plugin::bandFieldCount;
using PageHostValues=std::array<float,pageHostCount>;
inline constexpr std::size_t dynamicFieldCount=7;
inline constexpr int dynamicExtraBase=191+reservedHostParams;
inline constexpr int dynamicProxyBase=dynamicExtraBase+int((dsp::eq_parameters::capacity-1)*dynamicFieldCount);
using DynamicHostValues=std::array<std::array<float,dynamicFieldCount>,dsp::eq_parameters::capacity>;
inline constexpr int dynamicHostIndex(std::size_t slot,std::size_t field) noexcept {
 return slot==0?int(pageHostBase+field):dynamicExtraBase+int((slot-1)*dynamicFieldCount+field);
}
inline bool applyDynamicHost(plugin::PluginConfig& c,const DynamicHostValues& values){
 for(std::size_t slot=0;slot<values.size();++slot){
  if(!c.bands[slot])continue;
  auto& d=c.dynamics[slot].emplace();
  const auto& b=*c.bands[slot];
  d.frequency=b.frequency;d.q=b.q;d.placement=b.placement;
  d.type=b.type;
  for(std::size_t f=0;f<dynamicFieldCount;++f){
   const auto& field=pageHostFields[f];
   if(!PageBinding::editConfig(c,field.owner,field.key,values[slot][f],slot))return false;
  }
 }
 return true;
}
// Limiter. A setting that needs more delay than the running engine has waits for the stopped
// transport (PresetManager::latencyPending), so the delay never changes mid-song.
inline constexpr int limiterHostBase=dynamicProxyBase+int(dynamicFieldCount);
inline constexpr PageHostField limiterHostFields[]={
 {"OUTPUT","Limiter","enabled","Limiter"},
 {"OUTPUT","Limiter","thresholdDb","Threshold"},
 {"OUTPUT","Limiter","ceilingDb","Ceiling"},
 {"OUTPUT","Limiter","releaseMs","Release"},
 {"OUTPUT","Limiter","lookaheadMs","Lookahead"},
 {"OUTPUT","Limiter","mode","Mode"},
 {"OUTPUT","Limiter","channelLink","Link"}
};
using LimiterHostValues=std::array<float,std::size(limiterHostFields)>;
inline bool applyLimiterHost(plugin::PluginConfig& c,const LimiterHostValues& values){
 for(std::size_t i=0;i<values.size();++i){
  const auto& f=limiterHostFields[i];
  if(!PageBinding::editConfig(c,f.owner,f.key,values[i]))return false;
 }
 return true;
}

inline plugin::PluginConfig pageHostDefaults(){
 plugin::PluginConfig c;c.bands[0]=dsp::BandConfig{};c.dynamics[0]=dsp::DynamicConfig{};return c;
}
inline std::optional<std::size_t> pageSlot(const PageHostField& f){
 return f.tab=="DYNAMIC"?std::optional<std::size_t>{0}:std::nullopt;
}
inline bool applyPageHost(plugin::PluginConfig& c,const PageHostValues& values,const PageHostValues* previous=nullptr){
 if(!c.dynamics[0])c.dynamics[0]=dsp::DynamicConfig{};
 for(std::size_t i=0;i<pageHostCount;++i){
  if(previous&&values[i]==(*previous)[i])continue;
  const auto& f=pageHostFields[i];
  if(!PageBinding::editConfig(c,f.owner,f.key,values[i],pageSlot(f)))return false;
 }
 return true;
}
}


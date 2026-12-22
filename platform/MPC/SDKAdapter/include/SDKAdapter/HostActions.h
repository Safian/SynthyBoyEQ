#pragma once
// Host parameters after the limiter block: toolbar actions, selected-band
// proxies and per-slot extras. Append only; see HostParams.h for the table and params.lock for the indices.
// Actions are momentary bool parameters: the plugin acts on a rising edge seen while running and clears the
// flag itself, so a value restored from a project chunk is never executed (MPCPlugin.cpp, run()).
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/BandBinding.h>
namespace synthyboy::mpc {
enum HostAction:int {ActUndo,ActRedo,ActAbSlot,ActAbCopy,ActBandAdd,ActBandDelete,ActBandDuplicate,ActBandSplit,ActSplitMode,ActSolo,ActMono,ActionCount};
inline constexpr int actionHostBase=limiterHostBase+int(std::size(limiterHostFields));
// Per-slot dynamic options. The sole cut slope field lives in AdvancedHostFields.def.
// choices == 0 is a bool; the normalized value of a choice is index/(choices-1).
struct ExtraField {std::string_view owner,key,id,label; int choices;};
inline constexpr ExtraField extraFields[]={
 {"DynamicsGainComputer","mode","mode","Mode",2},
 {"EnvelopeFollower","detector","detector","Detect",2},
 {"EnvelopeFollower","autoTiming","autoTiming","Auto Timing",0},
 {"DynamicEQ","autoThreshold","autoThreshold","Auto Threshold",0},
 {"SidechainDetector","triggerMode","trigger","Trigger",2}
};
inline constexpr std::size_t extraFieldCount=std::size(extraFields);
inline constexpr int extraProxyBase=actionHostBase+ActionCount;   // selected_* aliases of the selected slot
inline constexpr int extraSlotBase=extraProxyBase+int(extraFieldCount);
inline constexpr int extraHostIndex(std::size_t slot,std::size_t field) noexcept {return extraSlotBase+int(slot*extraFieldCount+field);}
inline constexpr int hostParamCount=extraSlotBase+int(dsp::eq_parameters::capacity*extraFieldCount);
using ExtraHostValues=std::array<std::array<float,extraFieldCount>,dsp::eq_parameters::capacity>;
using BandHostValues=std::array<BandBinding::NormalizedBand,dsp::eq_parameters::capacity>;

inline float extraDefault(std::size_t f){
 return float(PageBinding::readConfig(pageHostDefaults(),extraFields[f].owner,extraFields[f].key,0).value_or(0.));
}
inline std::array<float,extraFieldCount> factoryExtras(){
 std::array<float,extraFieldCount> e{};for(std::size_t f=0;f<e.size();++f)e[f]=extraDefault(f);return e;
}
inline bool isCut(const dsp::BandConfig& b) noexcept {return b.type==dsp::FilterType::LowCut||b.type==dsp::FilterType::HighCut;}
// Applies the extras to the canonical config. Call after applyDynamicHost (which resets the dynamic configs).
inline bool applyExtraHost(plugin::PluginConfig& c,const ExtraHostValues& values){
 for(std::size_t slot=0;slot<values.size();++slot){
  if(!c.bands[slot]||!c.dynamics[slot])continue;
  for(std::size_t f=0;f<extraFieldCount;++f)
   if(!PageBinding::editConfig(c,extraFields[f].owner,extraFields[f].key,values[slot][f],slot))return false;
 }
 return true;
}
}

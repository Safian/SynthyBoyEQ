#pragma once
// Host parameters after the limiter block: toolbar actions, selected-band
// proxies and per-slot extras. See HostParams.h for the table and params.lock for the indices.
// Actions are momentary bool parameters: the host callback counts every press (MomentaryPresses), the control thread acts on it and clears the
// flag itself, so a value restored from a project chunk is never executed (MPCPlugin.cpp, run()).
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/BandBinding.h>
#include <atomic>
namespace synthyboy::mpc {
enum HostAction:int {ActUndo,ActRedo,ActAbSlot,ActAbCopy,ActBandAdd,ActBandDelete,ActBandDuplicate,ActBandSplit,ActSplitMode,ActSolo,ActMono,ActionCount};
// Presses of momentary host flags, counted where the host writes them, so that a press released before the next control tick is
// not lost and one that finds the engine busy waits. Written from host threads, consumed by the control thread.
template<std::size_t N> class MomentaryPresses {
 std::array<std::atomic<unsigned>,N> waiting_{};
 std::array<std::atomic<bool>,N> held_{};
public:
 void write(std::size_t i,bool on)noexcept{if(!on)held_[i].store(false,std::memory_order_release);else if(!held_[i].exchange(true,std::memory_order_acq_rel))waiting_[i].fetch_add(1,std::memory_order_release);}
 bool waiting(std::size_t i)const noexcept{return waiting_[i].load(std::memory_order_acquire)!=0;}
 // Takes one press and releases the flag, because the plugin clears the host value itself.
 void take(std::size_t i)noexcept{held_[i].store(false,std::memory_order_release);if(waiting(i))waiting_[i].fetch_sub(1,std::memory_order_acq_rel);}
 void clear()noexcept{for(std::size_t i=0;i<N;++i){waiting_[i].store(0,std::memory_order_release);held_[i].store(false,std::memory_order_release);}}
};
inline constexpr int actionHostBase=limiterHostBase+int(std::size(limiterHostFields));
// Per-slot dynamic options. The sole cut slope field lives in AdvancedHostFields.def.
// choices == 0 is a bool; the normalized value of a choice is index/(choices-1).
struct ExtraField {std::string_view owner,key,id,label; int choices;};
inline constexpr ExtraField extraFields[]={
 {"DynamicsGainComputer","mode","mode","Mode",2},
 {"EnvelopeFollower","detector","detector","Detector",2},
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

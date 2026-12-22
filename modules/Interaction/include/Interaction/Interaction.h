#pragma once
#include <PresetsAutomation/PresetsAutomation.h>
#include <ParametricEQ/ParametricEQ.h>
#include <Interaction/Selection.h>
#include <Interaction/NumericEntry.h>
#include <bitset>
#include <optional>
#include <string_view>
#include <cmath>
#include <cstdint>
#include <utility>
namespace synthyboy::dsp {
// Control-thread band editor. It owns the canonical selection model
// (BandSelection) and edits candidate copies of the bank; every edit commits
// only if the whole bank validates. Dynamic-band companions are the caller's.
class BandEditor {
 BandState state_{};BandSelection selection_{};double fs_;std::uint32_t nextId_=1;
 bool commit(const BandState& next,bool wholesale=false)noexcept{
  // Rejecting a bank must not consume or exhaust persistent ids.
  auto assigned=next;
  auto candidateId=nextId_;
  if(!assignBandIds(assigned,candidateId)||!validBandState(fs_,assigned))return false;
  nextId_=candidateId;
  state_=assigned;
  if(wholesale)selection_.invalidateAll(state_);
  else selection_.reconcile(state_);
  return true;
 }
public:
 explicit BandEditor(double fs):fs_(fs){}
 const BandState& state()const noexcept{return state_;}
 const auto& selection()const noexcept{return selection_.bits();}
 const BandSelection& model()const noexcept{return selection_;}
 BandSelection& model()noexcept{return selection_;}
 bool replace(const BandState& s)noexcept{return commit(s);}
 // Wholesale replacement (preset recall): drops selection and slot references.
 bool replaceAll(const BandState& s)noexcept{return commit(s,true);}
 // A new band (add, duplicate) always starts without an id and receives a fresh persistent one.
 std::optional<std::size_t> add(BandConfig b)noexcept{
  ParametricEQ::PreparedBand p;
  if(!std::isfinite(b.tiltSlope)||!ParametricEQ::prepareBand(fs_,b,p))return {};
  b.id=0;
  for(std::size_t i=0;i<state_.size();++i)if(!state_[i]){
   auto next=state_;next[i]=b;
   if(!commit(next))return {};
   selection_.select(state_,i);return i;
  }
  return {};
 }
 // Moves a band to another slot (a swap when the target is occupied). The band keeps its id, so the
 // selection and every BandRef follow it. Host automation stays on the slot, by the host's index binding.
 bool move(std::size_t from,std::size_t to)noexcept{
  if(from>=state_.size()||to>=state_.size()||from==to||!state_[from])return false;
  auto next=state_;std::swap(next[from],next[to]);return commit(next);
 }
 // Slot currently holding the band with this persistent id.
 std::optional<std::size_t> slotOf(BandRef r)const noexcept{return selection_.resolve(r);}
 bool select(std::size_t i,bool multi=false)noexcept{return selection_.select(state_,i,multi);}
 // Next (+1) or previous (-1) band by frequency; the reached band is selected.
 std::optional<std::size_t> step(int direction)noexcept{return selection_.step(state_,direction);}
 bool eraseSelected()noexcept{
  if(selection_.empty())return false;
  for(std::size_t i=0;i<state_.size();++i)if(selection_.contains(i))state_[i].reset();
  selection_.reconcile(state_);return true;
 }
 std::optional<std::size_t> duplicate(std::size_t i)noexcept{if(i>=state_.size()||!state_[i])return {};return add(*state_[i]);}
 bool adjustSelected(double frequencyRatio,double gainDelta)noexcept{
  if(selection_.empty()||!std::isfinite(frequencyRatio)||frequencyRatio<=0||!std::isfinite(gainDelta))return false;
  auto next=state_;
  for(std::size_t i=0;i<state_.size();++i)if(selection_.contains(i)){next[i]->frequency*=frequencyRatio;next[i]->gain+=gainDelta;}
  return commit(next);
 }
 // Numeric entry: set one field of one band to an absolute value.
 bool setValue(std::size_t slot,NumericField field,double value)noexcept{
  if(slot>=state_.size()||!state_[slot]||!std::isfinite(value))return false;
  auto next=state_;auto& b=*next[slot];
  switch(field){
   case NumericField::Frequency:b.frequency=value;break;
   case NumericField::Gain:b.gain=value;break;
   case NumericField::Q:b.q=value;break;
   default:return false;
  }
  return commit(next);
 }
 // Text entry on the focused band; invalid text or a value the filter
 // validation rejects leaves the bank unchanged.
 bool enter(NumericField field,std::string_view text)noexcept{
  const auto slot=selection_.primary();
  if(!slot)return false;
  const auto value=parseNumeric(text,field);
  return value&&setValue(*slot,field,*value);
 }
};
inline std::optional<double> pianoSnap(double hz,double reference=440)noexcept{if(!std::isfinite(hz)||!std::isfinite(reference)||hz<=0||reference<=0)return {};double y=std::exp2(std::round(12*(std::log2(hz)-std::log2(reference)))/12+std::log2(reference));if(!std::isfinite(y)||y<=0)return {};return y;}
inline std::optional<double> frequencyAt(double x,double low,double high)noexcept{if(!std::isfinite(x)||!std::isfinite(low)||!std::isfinite(high)||x<0||x>1||low<=0||high<=low)return {};if(x==0)return low;if(x==1)return high;return std::exp(std::log(low)+x*(std::log(high)-std::log(low)));}
inline std::optional<double> frequencyPosition(double f,double low,double high)noexcept{if(!std::isfinite(f)||!std::isfinite(low)||!std::isfinite(high)||low<=0||high<=low||f<low||f>high)return {};return (std::log(f)-std::log(low))/(std::log(high)-std::log(low));}
}

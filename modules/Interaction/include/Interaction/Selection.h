#pragma once
// Canonical band selection for the control thread: one owner for the selected
// set, the focused (primary) band, band navigation and slot generations.
// Host-neutral; it holds no band values and is never a second DSP state.
#include <PresetsAutomation/PresetsAutomation.h>
#include <ParametricEQ/ParametricEQ.h>
#include <array>
#include <bitset>
#include <cstdint>
#include <optional>

namespace synthyboy::dsp {

// A slot index plus the generation it had when the reference was taken. A slot
// that was vacated or reused since then no longer resolves.
struct SlotRef {
 std::size_t slot=0;
 std::uint32_t generation=0;
};

// A band by its persistent id (BandConfig::id), independent of the slot it currently occupies.
struct BandRef {
 std::uint32_t id=0;
};

class BandSelection {
public:
 static constexpr std::size_t capacity=ParametricEQ::capacity;
 using Bits=std::bitset<capacity>;
private:
 Bits selected_{},occupied_{};
 std::array<std::uint32_t,capacity> generation_{},ids_{}; // ids_: BandConfig::id seen per slot (0 = vacant or unassigned)
 std::optional<std::size_t> primary_;
 void fixPrimary() noexcept {
  if(selected_.none()){primary_.reset();return;}
  if(primary_&&selected_[*primary_])return;
  for(std::size_t i=0;i<capacity;++i)if(selected_[i]){primary_=i;return;}
 }
public:
 const Bits& bits() const noexcept {return selected_;}
 bool contains(std::size_t slot) const noexcept {return slot<capacity&&selected_[slot];}
 bool empty() const noexcept {return selected_.none();}
 // Focused band: target of Q-Link and numeric entry. Always a selected slot.
 std::optional<std::size_t> primary() const noexcept {return primary_;}

 // Observe the accepted bank. A band is followed by its persistent id (BandConfig::id): when it moved to
 // another slot, selection and focus move with it. A band that is gone leaves the selection. Bands without
 // an id (0) are tracked by slot occupancy only. A slot whose occupant changed gets a new generation.
 // Call after every bank change.
 void reconcile(const BandState& bank) noexcept {
  std::array<std::uint32_t,capacity> now{};
  for(std::size_t i=0;i<capacity;++i)now[i]=bank[i]?bank[i]->id:0;
  auto follow=[&](std::size_t old)->std::optional<std::size_t>{
   if(!occupied_[old])return {};
   const auto id=ids_[old];
   if(id==0)return bank[old]?std::optional<std::size_t>{old}:std::nullopt;
   for(std::size_t i=0;i<capacity;++i)if(now[i]==id)return i;
   return {};
  };
  Bits sel;std::optional<std::size_t> primary;
  for(std::size_t i=0;i<capacity;++i)if(selected_[i]){
   const auto to=follow(i);
   if(to){sel.set(*to);if(primary_&&*primary_==i)primary=to;}
  }
  for(std::size_t i=0;i<capacity;++i){
   const bool occ=bank[i].has_value();
   if(occ!=occupied_[i]||(ids_[i]!=0&&now[i]!=ids_[i]))++generation_[i];
   occupied_[i]=occ;ids_[i]=now[i];
  }
  selected_=sel;primary_=primary;fixPrimary();
 }
 // Bank replaced wholesale (preset recall, sketch replacement): every
 // outstanding SlotRef and the whole selection are dropped.
 void invalidateAll() noexcept {
  for(auto& g:generation_)++g;
  selected_.reset();primary_.reset();
 }
 void invalidateAll(const BandState& bank) noexcept {
  invalidateAll();
  for(std::size_t i=0;i<capacity;++i){occupied_[i]=bank[i].has_value();ids_[i]=bank[i]?bank[i]->id:0;}
 }
 void clear() noexcept {selected_.reset();primary_.reset();}

 bool select(const BandState& bank,std::size_t slot,bool additive=false) noexcept {
  reconcile(bank);
  if(slot>=capacity||!bank[slot])return false;
  if(!additive)selected_.reset();
  selected_.set(slot);primary_=slot;return true;
 }
 // Multi-select gesture: flips membership of one band.
 bool toggle(const BandState& bank,std::size_t slot) noexcept {
  reconcile(bank);
  if(slot>=capacity||!bank[slot])return false;
  selected_.flip(slot);
  if(selected_[slot])primary_=slot;
  fixPrimary();return true;
 }
 // Next/previous occupied band in ascending frequency order (ties by slot),
 // wrapping. With no focus, forward starts at the lowest and backward at the
 // highest band. Replaces the selection with the reached band.
 std::optional<std::size_t> step(const BandState& bank,int direction) noexcept {
  reconcile(bank);
  if(direction==0)return {};
  std::array<std::size_t,capacity> order{};std::size_t n=0;
  auto before=[&](std::size_t a,std::size_t b){
   return bank[a]->frequency<bank[b]->frequency||(bank[a]->frequency==bank[b]->frequency&&a<b);
  };
  for(std::size_t i=0;i<capacity;++i)if(bank[i]){
   std::size_t j=n++;
   while(j>0&&before(i,order[j-1])){order[j]=order[j-1];--j;}
   order[j]=i;
  }
  if(n==0)return {};
  std::size_t at=direction>0?n-1:0; // so that the first step lands on an end
  if(primary_)for(std::size_t k=0;k<n;++k)if(order[k]==*primary_)at=k;
  const std::size_t next=direction>0?(at+1)%n:(at+n-1)%n;
  selected_.reset();selected_.set(order[next]);primary_=order[next];
  return order[next];
 }

 std::optional<SlotRef> ref(std::size_t slot) const noexcept {
  if(slot>=capacity||!occupied_[slot])return {};
  return SlotRef{slot,generation_[slot]};
 }
 // Persistent reference: the band's id survives moves between slots, undo and recall of the same
 // state; it never resolves to a different band because ids are not reused. Needs an assigned id.
 std::optional<BandRef> bandRef(std::size_t slot) const noexcept {
  if(slot>=capacity||!occupied_[slot]||ids_[slot]==0)return {};
  return BandRef{ids_[slot]};
 }
 std::optional<std::size_t> resolve(const BandRef& r) const noexcept {
  if(r.id==0)return {};
  for(std::size_t i=0;i<capacity;++i)if(occupied_[i]&&ids_[i]==r.id)return i;
  return {};
 }
 std::optional<std::size_t> resolve(const SlotRef& r) const noexcept {
  if(r.slot>=capacity||!occupied_[r.slot]||generation_[r.slot]!=r.generation)return {};
  return r.slot;
 }
};

}

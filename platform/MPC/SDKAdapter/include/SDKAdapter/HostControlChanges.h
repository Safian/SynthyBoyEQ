#pragma once

#include <SDKAdapter/HostBank.h>
#include <SDKAdapter/HostView.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace synthyboy::mpc {
// A worker-owned view of the persistent DSP inputs. Slot zero shares its
// dynamic inputs with the first page fields and therefore has one SDK read.
class HostControlChanges {
 template<class Visit>
 static constexpr void visit(HostSnapshot& snapshot, Visit visit) noexcept {
  for(std::size_t slot=0;slot<snapshot.bands.size();++slot){
   for(std::size_t field=0;field<snapshot.bands[slot].size();++field)
    visit(bandHostIndex(slot,field),snapshot.bands[slot][field]);
   if(slot!=0)
    for(std::size_t field=0;field<dynamicFieldCount;++field)
     visit(dynamicHostIndex(slot,field),snapshot.dynamics[slot][field]);
   for(std::size_t field=0;field<extraFieldCount;++field)
    visit(extraHostIndex(slot,field),snapshot.extras[slot][field]);
   for(int field=0;field<SlotCount;++field)
    visit(slotHostIndex(slot,SlotIndex(field)),snapshot.extras2[slot][field]);
   visit(dynamicStereoLinkIndex(slot),snapshot.dynamicStereoLinks[slot]);
  }
  for(std::size_t field=0;field<snapshot.pages.size();++field)
   visit(int(pageHostBase+field),snapshot.pages[field]);
  for(std::size_t field=0;field<snapshot.limiter.size();++field)
   visit(limiterHostBase+int(field),snapshot.limiter[field]);
  for(int field=0;field<AdvCount;++field)
   visit(advIndex(AdvIndex(field)),snapshot.adv[field]);
  visit(outDeltaIndex,snapshot.outDelta);
 }

 static constexpr auto inputMask() noexcept {
  std::array<std::uint32_t,(completeHostParamTotal+31)/32> mask{};
  HostSnapshot snapshot{};
  visit(snapshot,[&](int index,float&){mask[index/32]|=std::uint32_t{1}<<(index%32);});
  return mask;
 }
 std::array<std::atomic<std::uint32_t>,(completeHostParamTotal+31)/32> pending_{};
 static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

 public:
 struct Difference {int index;float accepted,requested;};
 // DSP inputs that differ between two snapshots. Structural choices count when they have an effect; display and edge parameters never.
 static std::vector<Difference> differences(HostSnapshot accepted,HostSnapshot requested) {
  std::vector<Difference> result;
  std::array<float,completeHostParamTotal> before{};
  visit(accepted,[&](int index,float& value){before[std::size_t(index)]=value;});
  const bool structural=structuralFrom(accepted.adv)!=structuralFrom(requested.adv);
  visit(requested,[&](int index,float& value){
   if(before[std::size_t(index)]==value)return;
   if(index>=advBase&&index<advBase+AdvCount){
    const char role=advFields[index-advBase].role;
    if(role!='L'&&!(role=='S'&&structural))return;
   }
   if(index==outDeltaIndex)return;
   result.push_back({index,before[std::size_t(index)],value});
  });
  return result;
 }
 // The requested values with those of `indices` as they were accepted.
 template<class Indices> static HostSnapshot without(HostSnapshot accepted,HostSnapshot requested,const Indices& indices) {
  std::array<float,completeHostParamTotal> before{};
  visit(accepted,[&](int index,float& value){before[std::size_t(index)]=value;});
  visit(requested,[&](int index,float& value){if(std::find(std::begin(indices),std::end(indices),index)!=std::end(indices))value=before[std::size_t(index)];});
  std::copy_n(requested.pages.begin(),dynamicFieldCount,requested.dynamics[0].begin());
  return requested;
 }
 // Parts of a change set that are valid or invalid on their own: 0 is everything outside the bands, s+1 is band s.
 static constexpr std::size_t parts=dsp::eq_parameters::capacity+1;
 // Reduces requested to one part. False: that part has no change.
 static bool keepPart(const HostSnapshot& accepted,HostSnapshot& requested,std::size_t part) {
  auto kept=accepted;
  if(part==0){
   kept.pages=requested.pages;kept.limiter=requested.limiter;kept.adv=requested.adv;
   std::copy_n(accepted.pages.begin(),dynamicFieldCount,kept.pages.begin());   // the dynamic fields of the first band
  }else{
   const auto s=part-1;
   kept.bands[s]=requested.bands[s];kept.dynamics[s]=requested.dynamics[s];kept.extras[s]=requested.extras[s];kept.extras2[s]=requested.extras2[s];kept.dynamicStereoLinks[s]=requested.dynamicStereoLinks[s];
   if(s==0)std::copy_n(requested.pages.begin(),dynamicFieldCount,kept.pages.begin());
  }
  requested=kept;
  return !differences(accepted,requested).empty();
 }
 static std::size_t changedParts(const HostSnapshot& accepted,const HostSnapshot& requested) {
  std::size_t count=0;
  for(std::size_t part=0;part<parts;++part){auto one=requested;count+=keepPart(accepted,one,part);}
  return count;
 }
 // The SDK calls parameterChanged after storing the normalized value, even
 // for internal writes, state loading and documented host re-entry.
 void mark(int index) noexcept {
  static constexpr auto inputs=inputMask();
  if(index<0||index>=completeHostParamTotal)return;
  const auto bit=std::uint32_t{1}<<(index%32);
  if(inputs[index/32]&bit)pending_[index/32].fetch_or(bit,std::memory_order_release);
 }

 class Reader {
  HostSnapshot snapshot_{};
  std::array<float*,completeHostParamTotal> targets_{};
  void syncFirstBand() noexcept {
   std::copy_n(snapshot_.pages.begin(),dynamicFieldCount,snapshot_.dynamics[0].begin());
  }

  public:
  template<class Read>
  explicit Reader(Read read) noexcept {
   visit(snapshot_,[&](int index,float& value){targets_[index]=&value;value=read(index);});
   syncFirstBand();
  }
  Reader(const Reader&)=delete;
  Reader& operator=(const Reader&)=delete;

  template<class Read>
  void update(HostControlChanges& changes,Read read) noexcept {
   for(std::size_t word=0;word<changes.pending_.size();++word){
    auto& pending=changes.pending_[word];
    if(!pending.load(std::memory_order_acquire))continue;
    auto bits=pending.exchange(0,std::memory_order_acq_rel);
    // A write published after exchange leaves its bit for the next update.
    while(bits){
     const int index=int(word*32)+__builtin_ctz(bits);
     *targets_[index]=read(index);
     bits&=bits-1;
    }
   }
   syncFirstBand();
  }

  const HostSnapshot& snapshot() const noexcept {return snapshot_;}
 };
};
}

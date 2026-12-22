#pragma once

#include <SDKAdapter/HostBank.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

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
  }
  for(std::size_t field=0;field<snapshot.pages.size();++field)
   visit(int(pageHostBase+field),snapshot.pages[field]);
  for(std::size_t field=0;field<snapshot.limiter.size();++field)
   visit(limiterHostBase+int(field),snapshot.limiter[field]);
  for(int field=0;field<AdvCount;++field)
   visit(advIndex(AdvIndex(field)),snapshot.adv[field]);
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

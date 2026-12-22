#pragma once
// The skin writes step k to view_list. A write to the corresponding target
// closes the drawer even for an unchanged choice if the host emits the write.
#include <SDKAdapter/ChoiceListTargets.h>
#include <SDKAdapter/HostView.h>
#include <atomic>
#include <cmath>
#include <cstdint>
namespace synthyboy::mpc {
static_assert(choiceListCount < choiceListSteps);
static_assert(sizeof(choiceListTabs)/sizeof(*choiceListTabs)==choiceListCount);
static_assert([]{
 for(int i:choiceListTargets)if(i<0||i>=viewHostTotal||i==viewIndex(ViewList))return false;
 return true;
}());
inline int choiceListStep(float flag) noexcept {
 if(!(flag>=0.f&&flag<=1.f))return -1;
 const int k=int(std::lround(double(flag)*(choiceListSteps-1)));
 return k<=choiceListCount?k:-1;
}

class ChoiceListWatch {
 // Capture both taps in the SDK callbacks. They can arrive between ticks.
 // A new opening cancels a previous close, including for the same list.
 struct Snapshot {std::int8_t open;bool pending;std::uint16_t generation;};
 static_assert(choiceListSteps<=128&&sizeof(Snapshot)==4);
 static_assert(std::atomic<Snapshot>::is_always_lock_free);
 std::atomic<Snapshot> state_{Snapshot{0,false,0}};
 void requestClose(Snapshot watch) noexcept {
  // A concurrent reopen must not inherit the previous close.
  const Snapshot close{watch.open,true,watch.generation};
  state_.compare_exchange_strong(watch,close,std::memory_order_release,std::memory_order_relaxed);
 }
public:
 bool flagChanged(float flag) noexcept {
  const int k=choiceListStep(flag);
  auto cur=state_.load(std::memory_order_relaxed);
  for(;;){
   const Snapshot next{std::int8_t(k),k<0,std::uint16_t(cur.generation+1)};
   if(state_.compare_exchange_weak(cur,next,std::memory_order_release,std::memory_order_relaxed))break;
  }
  return k>0;
 }
 bool open()const noexcept{return state_.load(std::memory_order_acquire).open>0;}
 void targetWritten(int index) noexcept {
  const auto watch=state_.load(std::memory_order_acquire);
  if(watch.open>0&&!watch.pending&&choiceListTargets[watch.open-1]==index)requestClose(watch);
 }
 void tabShown(int tab) noexcept {
  // A newly opened list can precede the page callback. Compare the owner
  // of this opening, not the last tab the overlay happened to observe.
  const auto watch=state_.load(std::memory_order_acquire);
  if(watch.open>0&&!watch.pending&&tab!=choiceListTabs[watch.open-1])requestClose(watch);
 }
 // Only the worker notifies the host. A close writes zero through the SDK
 // and consequently calls flagChanged again, including on state restore.
 template<class Get> bool shouldClose(Get get) const noexcept {
  const auto watch=state_.load(std::memory_order_acquire);
  if(!watch.pending||choiceListStep(get(viewIndex(ViewList)))!=watch.open)return false;
  const auto latest=state_.load(std::memory_order_acquire);
  return latest.pending&&latest.open==watch.open&&latest.generation==watch.generation;
 }
};
}

#pragma once
// One list of the skin in the host's popup (MenuOverlay), the way of the SynthyBoy instrument (MpcKit skin-host-behaviour.md, "Host list").
// The skin's opener asks the host for the popup and writes the list's gate (HostView.h). The host never tells the plugin when its popup closes and
// has no way for a plugin to close it: the page's markers going and coming back show that it was there and is gone, and a chosen row asks the
// overlay for one tap beside the drawer.
#include <SDKAdapter/ChoiceListTargets.h>
#include <SDKAdapter/HostView.h>
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
namespace synthyboy::mpc {
static_assert(choiceListCount<=listSlots&&std::size(choiceListTargets)==choiceListCount&&std::size(choiceListCounts)==choiceListCount);
static_assert([]{
 for(int i:choiceListTargets)if(i<0||i>=viewHostTotal)return false;
 for(int n:choiceListCounts)if(n<2||n>listRows*listPages)return false;
 return true;
}());
// A popup that never covered the page did not open (MpcKit list_container.h).
inline constexpr double listGuardMs=1500;

class ChoiceListSession {
 struct Snapshot {std::int8_t open;bool covered;std::uint16_t generation;};
 static_assert(listSlots<=127&&sizeof(Snapshot)==4);
 static_assert(std::atomic<Snapshot>::is_always_lock_free);
 std::atomic<Snapshot> state_{Snapshot{0,false,0}};
 std::atomic<int> list_{0};
 std::atomic<bool> tap_{false};
 std::uint16_t watched_=0;double since_=0;   // control worker only
 void end(Snapshot seen) noexcept {
  // A concurrent opening must not inherit the end of the previous list.
  if(state_.compare_exchange_strong(seen,Snapshot{0,false,seen.generation},std::memory_order_acq_rel))tap_.store(false,std::memory_order_release);
 }
public:
 void opened(int k) noexcept {
  tap_.store(false,std::memory_order_release);
  list_.store(k,std::memory_order_release);
  auto now=state_.load(std::memory_order_relaxed);
  while(!state_.compare_exchange_weak(now,Snapshot{std::int8_t(k),false,std::uint16_t(now.generation+1)},std::memory_order_acq_rel)){}
 }
 bool open()const noexcept{return state_.load(std::memory_order_acquire).open>0;}
 // The list its rows belong to. It outlives the session: without a display layer nothing reports the popup, and its rows must work all the same.
 int list()const noexcept{return list_.load(std::memory_order_acquire);}
 void chosen() noexcept {if(open())tap_.store(true,std::memory_order_release);}
 bool takeTap() noexcept {return tap_.exchange(false,std::memory_order_acq_rel)&&open();}
 // The overlay's page check: >= 0 a page of this instance, -1 no page is in sight, -2 a page of another instance.
 void screenShown(int view) noexcept {
  auto now=state_.load(std::memory_order_acquire);
  if(now.open<=0)return;
  if(view==-1){
   if(!now.covered)state_.compare_exchange_strong(now,Snapshot{now.open,true,now.generation},std::memory_order_acq_rel);
  }else if(now.covered||view<0)end(now);
 }
 void poll(double nowMs) noexcept {
  const auto now=state_.load(std::memory_order_acquire);
  if(now.open<=0)return;
  if(now.generation!=watched_){watched_=now.generation;since_=nowMs;}
  else if(!now.covered&&nowMs-since_>=listGuardMs)end(now);
 }
 void reset() noexcept {end(state_.load(std::memory_order_acquire));}
};
}

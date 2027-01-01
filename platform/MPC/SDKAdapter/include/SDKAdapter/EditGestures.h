#pragma once
#include <SDKAdapter/HostBank.h>
#include <SDKAdapter/HostView.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>

namespace synthyboy::mpc {
// A finger on the host's own controls while a page of the plugin is shown. The host calls the same setter for automation and for a
// dial, so this is what tells them apart during playback: a drag moves a dial, a tap presses a button or picks a row.
// The overlay thread writes, the control thread reads.
class HostFinger {
 using Clock=std::chrono::steady_clock;
 static constexpr std::int64_t never=INT64_MIN/2,hold=500;   // ms, the pause that ends an edit (EditGestures)
 static constexpr int slop=4;                                // px, a drag starts beyond it
 std::atomic<std::int64_t> down_{never},last_{never};std::atomic<bool> dragged_{false},pressed_{false},graph_{false};
 int x_=0,y_=0;bool ours_=false;
 static std::int64_t ms(Clock::time_point t)noexcept{return std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count();}
public:
 enum class Event {Down,Move,Up};
 bool onDial()const noexcept{return pressed_.load(std::memory_order_relaxed);}
 bool onGraph()const noexcept{return graph_.load(std::memory_order_relaxed);}
 // `onGraph`: the touch began on the plugin's own drawing, which makes its own steps. `at`: when the screen saw it.
 void note(Event e,int x,int y,bool onGraph,Clock::time_point at)noexcept{
  const bool ours=e==Event::Down?onGraph:ours_;
  pressed_.store(e!=Event::Up&&!ours,std::memory_order_relaxed);graph_.store(e!=Event::Up&&ours,std::memory_order_relaxed);
  if(e==Event::Down){
   ours_=onGraph;x_=x;y_=y;
   if(!ours_){dragged_.store(false,std::memory_order_relaxed);down_.store(ms(at),std::memory_order_relaxed);}
  }
  if(ours_)return;
  if(std::abs(x-x_)>slop||std::abs(y-y_)>slop)dragged_.store(true,std::memory_order_relaxed);
  last_.store(ms(at),std::memory_order_release);
 }
 // The finger can have written a control of this kind around `now`.
 bool writes(bool continuous,Clock::time_point now)const noexcept{
  const auto last=last_.load(std::memory_order_acquire);
  return ms(now)-last<=hold&&(!continuous||dragged_.load(std::memory_order_relaxed));
 }
 bool downBefore(Clock::time_point t)const noexcept{return down_.load(std::memory_order_relaxed)<=ms(t);}
};
// Groups host parameter writes into undo steps on the control thread. The SDK passes plain setParameter calls and no
// begin/end marker for a dial, Q-Link or touch drag, so a gesture is a run of writes to the same controls without a long pause.
// Two controls moved together share one step: alternating groups would add a step per write and flush the history again.
class EditGestures {
public:
 using Clock=std::chrono::steady_clock;
 // a choice of this project. Key 61, Q-Link steps through the host: up to 480 ms apart they share one Undo step, from 560 ms each has its own.
 static constexpr std::chrono::milliseconds window{500};
private:
 // Keeps these ids apart from the 32-bit groups of LiveGraphTouch.
 static constexpr std::uint64_t base=std::uint64_t{1}<<63;
 std::array<Clock::time_point,completeHostParamTotal> last_{};
 std::array<bool,completeHostParamTotal> known_{};
 std::uint64_t sequence_=0;bool open_=false;
public:
 // Changed is a range of host parameter indices. Returns the history group for a commit of exactly these changes.
 template<class Changed> std::uint64_t group(const Changed& changed,Clock::time_point now) noexcept {
  bool moving=open_;
  for(const int index:changed)moving=moving&&known_[std::size_t(index)]&&now-last_[std::size_t(index)]<=window;
  if(!moving){++sequence_;open_=true;}
  return base|sequence_;
 }
 // Only accepted commits keep a gesture alive.
 template<class Changed> void accepted(const Changed& changed,Clock::time_point now) noexcept {
  for(const int index:changed){last_[std::size_t(index)]=now;known_[std::size_t(index)]=true;}
 }
 // Undo, redo, recall or a state load ends every running gesture.
 void close() noexcept {open_=false;}
};
}

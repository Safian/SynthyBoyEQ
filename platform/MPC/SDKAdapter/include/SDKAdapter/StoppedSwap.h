#pragma once
// Hand-over of a rebuilt processing object (a PresetManager with a new latency, holding the old one's undo history and A/B store)
// from the control worker to the audio thread.
// The audio thread takes the offered object only while the transport is stopped; the old one is returned to the control thread,
// which destroys it. Single control producer, single audio consumer, no allocation or lock on the audio side.
#include <ParameterSmoother/ParameterSmoother.h>
#include <algorithm>
#include <atomic>
#include <cstddef>
namespace synthyboy::mpc {
// Audio thread: the output around such a swap. The block before it fades out. The new object starts without a past, so its output
// stays silent for its own latency and then fades in.
class SwapFade {
 static constexpr int length=256;
 std::size_t hold_=0;int at_=length;
 static float gain(double t) noexcept {return float(dsp::fadeShape(t));}
public:
 bool down() const noexcept {return at_==0;}
 void out(float* const* channels,int count,int frames) noexcept {
  const float from=gain(double(at_)/length);
  for(int c=0;c<count;++c)if(channels[c])for(int i=0;i<frames;++i)channels[c][i]*=from*gain(double(frames-1-i)/double(frames));
  if(frames>0){at_=0;hold_=0;}
 }
 // The new object took over.
 void wait(std::size_t latency) noexcept {at_=0;hold_=latency;}
 void in(float* const* channels,int count,int frames) noexcept {
  if(at_==length)return;
  for(int i=0;i<frames;++i){
   if(hold_)--hold_;else at_=std::min(length,at_+1);
   const float now=gain(double(at_)/length);
   for(int c=0;c<count;++c)if(channels[c])channels[c][i]*=now;
  }
 }
};
template<class T> class StoppedSwap {
 std::atomic<T*> active_{nullptr},pending_{nullptr},retired_{nullptr};
public:
 // Control thread, audio not running (prepare): the object in use.
 void install(T* p) noexcept {active_.store(p,std::memory_order_release);pending_.store(nullptr,std::memory_order_release);retired_.store(nullptr,std::memory_order_release);}
 // Control thread: offer a prepared object; false while an earlier offer has not been taken.
 bool offer(T* p) noexcept {T* none=nullptr;return pending_.compare_exchange_strong(none,p,std::memory_order_acq_rel);}
 // Control thread: take the offer back if audio has not taken it (stopped / destroyed worker).
 T* withdraw() noexcept {return pending_.exchange(nullptr,std::memory_order_acq_rel);}
 bool pending() const noexcept {return pending_.load(std::memory_order_acquire)!=nullptr;}
 // Control thread: the object audio no longer uses, once per swap.
 T* takeRetired() noexcept {return retired_.exchange(nullptr,std::memory_order_acq_rel);}
 T* active() const noexcept {return active_.load(std::memory_order_acquire);}
 // Audio thread, once per block: the object to process with. `stopped` = the host reports a stopped transport.
 T* acquire(bool stopped) noexcept {
  // Claim once. A concurrent withdraw may destroy the object as soon as it wins.
  if(stopped)if(T* next=pending_.exchange(nullptr,std::memory_order_acq_rel)){
   T* old=active_.exchange(next,std::memory_order_acq_rel);
   retired_.store(old,std::memory_order_release);
  }
  return active_.load(std::memory_order_acquire);
 }
};
}

#pragma once
// Hand-over of a rebuilt processing object (a PresetManager with a new latency) from the control worker to the audio thread.
// The audio thread takes the offered object only while the transport is stopped; the old one is returned to the control thread,
// which destroys it. Single control producer, single audio consumer, no allocation or lock on the audio side.
#include <atomic>
namespace synthyboy::mpc {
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

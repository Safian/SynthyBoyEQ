#pragma once
// Lifecycle helpers of the MPC plugin (host-independent, testable without the SDK).
// The SDK clears prepared_ on every effSetSampleRate / effSetBlockSize and prepares in effMainsChanged or lazily inside processReplacing, and the
// host contract allows lifecycle calls concurrent with process: prepare must rebuild nothing that is already right, and a rebuild must never free
// what a running process() reads.
#include <atomic>
#include <chrono>
#include <cstddef>
#include <new>
#include <thread>
#include <type_traits>

namespace synthyboy::mpc {
// True when prepare has nothing to rebuild: an engine exists and was built for exactly this rate and block.
inline bool prepareUnchanged(bool built,double sr,double builtSr,int block,std::size_t builtBlock) noexcept {
 return built&&block>0&&sr==builtSr&&static_cast<std::size_t>(block)==builtBlock;
}
// Hand-off between the audio thread (process) and a teardown/rebuild (prepare). Sequentially consistent on both sides (Dekker): either process()
// sees the rebuild flag and outputs silence, or the rebuild sees process() running and waits for it.
class ProcessGate {
 std::atomic<bool> rebuilding_{false},inProcess_{false};
public:
 // Audio thread: true = the block may use the engine; false = a rebuild is pending, output silence. Pair every true with leave().
 bool enter() noexcept {
  inProcess_.store(true,std::memory_order_seq_cst);
  if(!rebuilding_.load(std::memory_order_seq_cst)){return true;}
  inProcess_.store(false,std::memory_order_seq_cst);return false;
 }
 void leave() noexcept {inProcess_.store(false,std::memory_order_release);}
 // Any thread: new blocks get silence from now on (does not wait). Used when the audio thread itself defers a rebuild.
 void hold() noexcept {rebuilding_.store(true,std::memory_order_seq_cst);}
 // Control thread: raise the flag and wait until the block in flight (if any) has left. False = it did not leave in time: the caller must not free anything.
 bool begin(std::chrono::milliseconds timeout=std::chrono::milliseconds(2000)){
  rebuilding_.store(true,std::memory_order_seq_cst);
  const auto end=std::chrono::steady_clock::now()+timeout;
  while(inProcess_.load(std::memory_order_seq_cst)){
   if(std::chrono::steady_clock::now()>=end)return false;
   std::this_thread::sleep_for(std::chrono::microseconds(200));
  }
  return true;
 }
 void end() noexcept {rebuilding_.store(false,std::memory_order_seq_cst);}
 bool rebuilding()const noexcept {return rebuilding_.load(std::memory_order_acquire);}
 bool inProcess()const noexcept {return inProcess_.load(std::memory_order_acquire);}
};
// RAII for ProcessGate::begin/end.
class RebuildScope {
 ProcessGate& g_;bool ok_;
public:
 explicit RebuildScope(ProcessGate& g):g_(g),ok_(g.begin()){}
 ~RebuildScope(){g_.end();}
 RebuildScope(const RebuildScope&)=delete;RebuildScope& operator=(const RebuildScope&)=delete;
 bool ok()const noexcept{return ok_;}
};
// Value-initialises an object in place: `x={}` builds a temporary of the full size on the stack first, which a 364 KB AnalyzerFrame must never do.
template<class T> inline void resetInPlace(T& t) noexcept {
 static_assert(std::is_trivially_destructible_v<T>,"resetInPlace is for plain data");
 ::new(static_cast<void*>(&t)) T{};
}
}

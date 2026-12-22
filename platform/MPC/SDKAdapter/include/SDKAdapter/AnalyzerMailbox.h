#pragma once
#include <SDKAdapter/AnalyzerScene.h>
#include <atomic>
#include <array>
namespace synthyboy::mpc {
// Latest-value triple buffer. Exactly one producer and one consumer.
// Each endpoint exclusively owns its working slot; the atomic middle slot
// transfers ownership. No allocation, locks, spinning or overwritten reads.
class AnalyzerMailbox {
 static constexpr unsigned dirty=4, indexMask=3;
 std::array<AnalyzerFrame,3> frames_{};
 std::atomic<unsigned> middle_{1};
 unsigned write_=2, read_=0;
 static_assert(std::atomic<unsigned>::is_always_lock_free);
public:
 // Producer: fill the working slot in place, then commit(). No temporary frame (364 KB) is ever built on a stack.
 AnalyzerFrame& beginWrite() noexcept {return frames_[write_];}
 void commit() noexcept {write_=middle_.exchange(write_|dirty,std::memory_order_acq_rel)&indexMask;}
 void publish(const AnalyzerFrame& frame) noexcept {
  frames_[write_]=frame;
  commit();
 }
 // Consumer only. Output is unchanged when no new frame is available.
 bool takeLatest(AnalyzerFrame& out) noexcept {
  if(!(middle_.load(std::memory_order_acquire)&dirty))return false;
  read_=middle_.exchange(read_,std::memory_order_acq_rel)&indexMask;
  out=frames_[read_];
  return true;
 }
};
}

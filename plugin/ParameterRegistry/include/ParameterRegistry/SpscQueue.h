#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>
namespace synthyboy::plugin {
// Single producer and single consumer only. The producer owns write_, consumer owns read_.
// Capacity usable entries, one sentinel. Full means reject newest; no blocking or overwrite.
template<class T, std::size_t Capacity> class SpscQueue {
 static_assert(Capacity>0 && Capacity<UINT32_MAX);
 static_assert(std::is_trivially_copyable_v<T> && std::is_nothrow_copy_assignable_v<T>);
 static_assert(std::atomic<std::uint32_t>::is_always_lock_free,"Target requires lock-free 32-bit atomics");
 std::array<T,Capacity+1> entries_{};
 alignas(64) std::atomic<std::uint32_t> write_{0};
 alignas(64) std::atomic<std::uint32_t> read_{0};
 static constexpr std::uint32_t advance(std::uint32_t i) noexcept {return i==Capacity?0:i+1;}
public:
 // Producer only. With a single producer and no intervening push, a true result
 // guarantees the next push can succeed: the consumer can only free entries.
 bool canPush() const noexcept {return advance(write_.load(std::memory_order_relaxed))!=read_.load(std::memory_order_acquire);}
 bool tryPush(const T& value) noexcept {
  const auto w=write_.load(std::memory_order_relaxed), next=advance(w);
  if(next==read_.load(std::memory_order_acquire))return false;
  entries_[w]=value;write_.store(next,std::memory_order_release);return true;
 }
 // Large entries are built and read in place. Producer: the free entry to fill, null when full; publish() hands it over.
 T* claim() noexcept {return canPush()?&entries_[write_.load(std::memory_order_relaxed)]:nullptr;}
 void publish() noexcept {write_.store(advance(write_.load(std::memory_order_relaxed)),std::memory_order_release);}
 // Consumer: the oldest entry, null when empty; it stays valid until release().
 const T* front() const noexcept {const auto rd=read_.load(std::memory_order_relaxed);return rd==write_.load(std::memory_order_acquire)?nullptr:&entries_[rd];}
 void release() noexcept {read_.store(advance(read_.load(std::memory_order_relaxed)),std::memory_order_release);}
 // Consumer observation; caller must arrange an exclusive producer mode if used as a precondition.
 bool empty()const noexcept{return read_.load(std::memory_order_relaxed)==write_.load(std::memory_order_acquire);}
 bool tryPop(T& value) noexcept {
  const auto rd=read_.load(std::memory_order_relaxed);
  if(rd==write_.load(std::memory_order_acquire))return false;
  value=entries_[rd];read_.store(advance(rd),std::memory_order_release);return true;
 }
 // Both endpoints must be stopped before reset or destruction.
 void resetStopped() noexcept {read_.store(0,std::memory_order_relaxed);write_.store(0,std::memory_order_relaxed);}
 static constexpr std::size_t capacity=Capacity;
};
}

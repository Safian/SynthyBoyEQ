#pragma once
#include <SDKAdapter/HostView.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>

namespace synthyboy::mpc {
// Numbered parameters written through a selected-band alias (lists, Q-Links, the Dynamic page), waiting for the control thread.
class AliasWrites {
 std::array<std::atomic<std::uint32_t>,(completeHostParamTotal+31)/32> pending_{};
public:
 void mark(int index) noexcept {
  if(index>=0&&index<completeHostParamTotal)pending_[std::size_t(index/32)].fetch_or(std::uint32_t{1}<<(index%32),std::memory_order_release);
 }
 bool marked(int index) const noexcept {return index>=0&&index<completeHostParamTotal&&pending_[std::size_t(index/32)].load(std::memory_order_acquire)>>(index%32)&1u;}
 void clear(int index) noexcept {
  if(index>=0&&index<completeHostParamTotal)pending_[std::size_t(index/32)].fetch_and(~(std::uint32_t{1}<<(index%32)),std::memory_order_acq_rel);
 }
 // Visits up to `most` marked parameters; the others stay marked for the next call.
 template<class Visit> void take(Visit&& visit,int most=completeHostParamTotal) {
  for(std::size_t word=0;word<pending_.size();++word)
   for(auto bits=pending_[word].load(std::memory_order_acquire);bits;bits&=bits-1){
    if(most--<=0)return;
    pending_[word].fetch_and(~(bits&-bits),std::memory_order_acq_rel);
    visit(int(word*32)+__builtin_ctz(bits));
   }
 }
};
// User edits of numbered parameters that the host does not see by itself. MPC OS records them in Write mode only between
// audioMasterBeginEdit and audioMasterEndEdit (measured on Key 61, modules/PresetsAutomation/docs/verification.md); a plain
// audioMasterAutomate moves the control and is left out of the automation. One run of writes to a parameter is one edit.
class HostEdits {
public:
 using Clock=std::chrono::steady_clock;
 enum class Call {Begin,Value,End};
 static constexpr std::chrono::milliseconds hold{250};   // a choice of this project: an edit ends this long after its last value
private:
 std::array<Clock::time_point,completeHostParamTotal> last_{};
 std::array<bool,completeHostParamTotal> open_{};
 int count_=0;
public:
 template<class Send> void changed(int index,Clock::time_point now,Send&& send) {
  if(index<0||index>=completeHostParamTotal)return;
  const auto i=std::size_t(index);
  if(!open_[i]){open_[i]=true;++count_;send(Call::Begin,index);}
  last_[i]=now;send(Call::Value,index);
 }
 template<class Send> void closeIdle(Clock::time_point now,Send&& send) {
  for(std::size_t i=0;count_&&i<open_.size();++i)
   if(open_[i]&&now-last_[i]>=hold){open_[i]=false;--count_;send(Call::End,int(i));}
 }
};
}

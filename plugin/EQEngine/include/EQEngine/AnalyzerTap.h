#pragma once
#include <ParameterRegistry/SpscQueue.h>
#include <array>
#include <cstdint>
namespace synthyboy::plugin {
struct AnalyzerPacket {
 static constexpr std::size_t frames=128;
 std::uint64_t firstSample=0;
 std::array<float,frames> preL{},preR{},postL{},postR{},externalL{},externalR{};
 bool externalAvailable=false;
 bool latencyKnown=false;std::uint32_t latencySamples=0;std::uint64_t timelineEpoch=0;
 // Directly before and after the filters (static, dynamic, spectral, character), the output later by filterLatency samples.
 std::array<float,frames> filterInL{},filterInR{},filterOutL{},filterOutR{};
 std::uint32_t filterLatency=0;
};
// One sample of the filter taps.
struct FilterTapSample {float inL=0,inR=0,outL=0,outR=0;};
// One audio producer, one analysis consumer. No FFT or allocation on producer.
class AnalyzerTap {
 SpscQueue<AnalyzerPacket,32> queue_;
 AnalyzerPacket packet_{};
 std::size_t used_=0;
 std::uint64_t position_=0;
 bool enabled_=false,latencyKnown_=false;std::uint32_t latency_=0,filterLatency_=0;std::uint64_t epoch_=0;
public:
 void configureStopped(bool enabled) noexcept {enabled_=enabled;resetStopped();}
 void resetStopped() noexcept {queue_.resetStopped();used_=0;position_=0;epoch_=0;latencyKnown_=false;latency_=filterLatency_=0;}
 // Audio owner (or stopped owner) only.
 void setFilterLatency(std::size_t samples)noexcept{if(samples<=UINT32_MAX)filterLatency_=static_cast<std::uint32_t>(samples);}
 // Audio owner (or stopped owner) only: invalidate partial packets, not the
 // consumer-owned queue. Sample timestamps remain actual input sample indices.
 void setLatencyAudio(std::size_t samples)noexcept{if(samples>UINT32_MAX)return;const auto latency=static_cast<std::uint32_t>(samples);if(!latencyKnown_||latency_!=latency){latency_=latency;latencyKnown_=true;used_=0;++epoch_;}}
 void push(float preL,float preR,float postL,float postR,float extL,float extR,bool available,const FilterTapSample& filter={}) noexcept {
  if(!enabled_)return;
  if(used_&&packet_.externalAvailable!=available)used_=0;
  if(!used_){packet_.firstSample=position_;packet_.externalAvailable=available;packet_.latencyKnown=latencyKnown_;packet_.latencySamples=latency_;packet_.timelineEpoch=epoch_;packet_.filterLatency=filterLatency_;}
  packet_.filterInL[used_]=filter.inL;packet_.filterInR[used_]=filter.inR;packet_.filterOutL[used_]=filter.outL;packet_.filterOutR[used_]=filter.outR;
  packet_.preL[used_]=preL;packet_.preR[used_]=preR;packet_.postL[used_]=postL;packet_.postR[used_]=postR;
  packet_.externalL[used_]=available?extL:0;packet_.externalR[used_]=available?extR:0;
  ++position_;if(++used_==AnalyzerPacket::frames){queue_.tryPush(packet_);used_=0;}
 }
 bool poll(AnalyzerPacket& packet) noexcept {return queue_.tryPop(packet);}
};
}

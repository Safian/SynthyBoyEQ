#include <PresetManager/PresetManager.h>
#include <EQEngine/AlignedAnalyzerPair.h>
#include "AllocationProbe.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <thread>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
using namespace synthyboy;
int main(){
 std::array<float,1024> l{},r{};auto fill=[&](float x=.1f){l.fill(x);r.fill(-x);};
 plugin::PresetManager manager(48000,{},plugin::HostNegotiatedLatency{});CHECK(manager.fullLiveEnabled()&&manager.hostNegotiatedLatency()&&manager.latency()==0);manager.configureAnalyzerStopped(true);
 auto state=manager.state();state.advanced.spectralFFT=128;state.advanced.spectral.rangeDb=0;state.output.outputGainDb=6;CHECK(!manager.commitLive(state));auto request=manager.requestHostRecall(state);CHECK(request&&request->oldSamples==0&&request->newSamples==128&&manager.fullRecallBusy()&&!manager.hostRecallReady(request->token)&&manager.state().advanced.spectralFFT==0);
 CHECK(!manager.commitLive(state)&&!manager.commit(state)&&!manager.saveAB(0));fill();CHECK(!manager.processHostBoundary(l.data(),r.data(),l.size(),request->token,128)&&l[0]==.1f&&l.back()==.1f);
 allocation_probe::start();const bool warm=manager.process(l.data(),r.data(),l.size());auto alloc=allocation_probe::stop();CHECK(warm&&!alloc.allocations&&!alloc.deallocations&&manager.hostRecallReady(request->token)&&manager.latency()==0);for(float x:l)CHECK(x==.1f);
 plugin::AnalyzerPacket packet;std::uint64_t oldEpoch=0;bool oldSeen=false;while(manager.pollAnalyzer(packet)){CHECK(packet.latencyKnown&&packet.latencySamples==0);oldEpoch=packet.timelineEpoch;oldSeen=true;}CHECK(oldSeen);
 fill();CHECK(!manager.processHostBoundary(l.data(),r.data(),l.size(),request->token,127)&&!manager.processScheduledAutomation(l.data(),r.data(),l.size(),request->token,1,128)&&l[0]==.1f&&manager.latency()==0);
 allocation_probe::start();const bool applied=manager.processHostBoundary(l.data(),r.data(),l.size(),request->token,128);alloc=allocation_probe::stop();CHECK(applied&&!alloc.allocations&&!alloc.deallocations&&manager.latency()==128);for(float x:l)CHECK(std::abs(x-.1*std::pow(10.,.3))<1e-6);
 CHECK(manager.state().advanced.spectralFFT==0);auto outcome=manager.pollHostRecall();CHECK(outcome&&outcome->token==request->token&&outcome->applied&&!manager.fullRecallBusy()&&manager.state().advanced.spectralFFT==128);
 bool newSeen=false;while(manager.pollAnalyzer(packet)){CHECK(packet.latencyKnown&&packet.latencySamples==128&&packet.timelineEpoch!=oldEpoch&&packet.firstSample>=1024);newSeen=true;}CHECK(newSeen);
 plugin::EQTelemetry telemetry;CHECK(manager.pollTelemetry(telemetry)&&telemetry.latencySamples==128&&telemetry.appliedTransactions==1);
 fill();CHECK(!manager.processHostBoundary(l.data(),r.data(),l.size(),request->token,128)&&l[0]==.1f);
 // Decrease latency through the same handshake, including history traversal.
 auto undo=manager.requestHostUndo();CHECK(undo&&undo->token!=request->token&&undo->oldSamples==128&&undo->newSamples==0);CHECK(manager.process(l.data(),r.data(),l.size())&&manager.hostRecallReady(undo->token));fill();CHECK(manager.processHostBoundary(l.data(),r.data(),l.size(),undo->token,0)&&manager.latency()==0&&l.back()==.1f);outcome=manager.pollHostRecall();CHECK(outcome&&outcome->applied&&manager.state().advanced.spectralFFT==0);
 auto redo=manager.requestHostRedo();CHECK(redo&&manager.cancelHostRecall(redo->token));fill();CHECK(manager.process(l.data(),r.data(),l.size()));outcome=manager.pollHostRecall();CHECK(outcome&&!outcome->applied&&manager.latency()==0&&manager.state().advanced.spectralFFT==0&&!manager.fullRecallBusy());
 redo=manager.requestHostRedo();CHECK(redo);fill();CHECK(manager.process(l.data(),r.data(),l.size())&&manager.hostRecallReady(redo->token)&&manager.cancelHostRecall(redo->token));fill();CHECK(manager.process(l.data(),r.data(),l.size()));outcome=manager.pollHostRecall();CHECK(outcome&&!outcome->applied&&!manager.fullRecallBusy());
 // Stop-before-callback recovery: old state survives and tokens are not recycled.
 redo=manager.requestHostRedo();CHECK(redo);const auto abortedToken=redo->token;CHECK(manager.abortHostRecallStopped()&&!manager.fullRecallBusy()&&manager.latency()==0);
 redo=manager.requestHostRedo();CHECK(redo&&redo->token!=abortedToken&&manager.abortHostRecallStopped());
 // Equal-latency structural event: starts a warmed full-engine fade at exact offset, not at a block boundary.
 auto scheduled=manager.state();scheduled.advanced.character=dsp::CharacterMode::Warm;scheduled.advanced.naturalPhaseTaps=65;auto event=manager.requestScheduledAutomation(scheduled);CHECK(event&&event->oldSamples==0&&event->newSamples==0);fill(.4f);CHECK(manager.process(l.data(),r.data(),l.size())&&manager.hostRecallReady(event->token));fill(.4f);
 const auto target=dsp::CharacterProcessing::shape(.4f,dsp::CharacterMode::Warm);
 allocation_probe::start();const bool eventOK=manager.processScheduledAutomation(l.data(),r.data(),128,event->token,91,0);alloc=allocation_probe::stop();CHECK(eventOK&&!alloc.allocations&&!alloc.deallocations&&!manager.cancelHostRecall(event->token));
 for(std::size_t i=0;i<91;++i)CHECK(std::abs(l[i]-.4)<1e-7);
 CHECK(std::abs(l[91]-(.4f+(target-.4f)/240))<1e-7&&std::abs(l[127]-(.4f+(target-.4f)*37/240))<1e-7);
 fill(.4f);CHECK(manager.process(l.data(),r.data(),l.size())&&std::abs(l.back()-target)<1e-7);outcome=manager.pollHostRecall();CHECK(outcome&&outcome->applied&&manager.state().advanced.naturalPhaseTaps==65&&!manager.fullRecallBusy());
 // Fixed-budget fallback also schedules structural changes exactly within its aligned timeline.
 plugin::PresetManager fixed(48000,{},512);auto targetState=fixed.state();targetState.advanced.spectralFFT=128;targetState.advanced.spectral.rangeDb=0;targetState.output.outputGainDb=6;event=fixed.requestScheduledAutomation(targetState);CHECK(event&&event->oldSamples==512&&event->newSamples==512);fill();CHECK(fixed.process(l.data(),r.data(),l.size())&&fixed.hostRecallReady(event->token));fill();CHECK(fixed.processScheduledAutomation(l.data(),r.data(),l.size(),event->token,75,512));
 for(std::size_t i=0;i<75;++i){CHECK(std::abs(l[i]-.1)<1e-7);}
 CHECK(l[75]>.1&&std::abs(l.back()-.1*std::pow(10.,.3))<1e-6);outcome=fixed.pollHostRecall();CHECK(outcome&&outcome->applied&&fixed.latency()==512);
 // Analysis can follow per-packet latency changes and must reset its frame history.
 plugin::AlignedAnalyzerPair follower(128,64,plugin::AnalyzerSource::PreLeft,plugin::AnalyzerSource::PostLeft,false,dsp::WindowFunction::Rectangular,0,true);
 plugin::AlignedAnalyzerPair strict(128,64,plugin::AnalyzerSource::PreLeft,plugin::AnalyzerSource::PostLeft,true,dsp::WindowFunction::Rectangular);
 std::size_t count=0;bool valid=true;auto cb=[&](std::uint64_t end,const std::uint8_t* flags,std::size_t bins){++count;valid=valid&&bins==65&&flags[8]==1&&end>=128;};
 auto packetAt=[&](std::uint64_t first,unsigned latency,unsigned epoch){plugin::AnalyzerPacket p;p.firstSample=first;p.latencyKnown=true;p.latencySamples=latency;p.timelineEpoch=epoch;for(std::size_t i=0;i<p.frames;++i){const auto j=first+i;p.preL[i]=static_cast<float>(.5*std::cos(2*dsp::pi*8*j/128.));p.postL[i]=j>=latency?static_cast<float>(.5*std::cos(2*dsp::pi*8*(j-latency)/128.)):0.f;}return p;};
 packet=packetAt(0,0,1);CHECK(follower.consume(packet,-20,1e-8,cb)&&count==1&&valid);CHECK(strict.consume(packet,-20,1e-8,[](auto...){}));packet=packetAt(128,37,2);CHECK(follower.consume(packet,-20,1e-8,cb)&&count==1);CHECK(!strict.consume(packet,-20,1e-8,[](auto...){}));packet=packetAt(256,37,2);CHECK(follower.consume(packet,-20,1e-8,cb)&&count==3&&valid);
 // A real producer/audio-owner handoff for variable latency. No control-owned
 // history or path ownership is touched by the audio callback.
 plugin::PresetManager threaded(48000,{},plugin::HostNegotiatedLatency{});std::atomic<std::uint32_t> token{0};std::atomic<std::size_t> latency{0};std::atomic<bool> done{false},abort{false};std::atomic<unsigned> committed{0};
 std::thread producer([&]{for(unsigned i=0;i<12&&!abort.load(std::memory_order_acquire);++i){auto s=threaded.state();s.advanced.spectralFFT=(i%2==0?128:0);s.advanced.spectral.rangeDb=0;auto q=threaded.requestHostRecall(s);if(!q){abort.store(true,std::memory_order_release);break;}latency.store(q->newSamples,std::memory_order_relaxed);token.store(q->token,std::memory_order_release);for(;;){if(abort.load(std::memory_order_acquire))break;auto result=threaded.pollHostRecall();if(result){if(!result->applied){abort.store(true,std::memory_order_release);break;}++committed;break;}std::this_thread::yield();}}done.store(true,std::memory_order_release);});
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);bool finite=true;std::uint32_t used=0;
 while(!done.load(std::memory_order_acquire)&&!abort.load(std::memory_order_acquire)){fill();const auto next=token.load(std::memory_order_acquire);if(next&&next!=used&&threaded.hostRecallReady(next)){if(!threaded.processHostBoundary(l.data(),r.data(),256,next,latency.load(std::memory_order_relaxed)))finite=false;else used=next;}else if(!threaded.process(l.data(),r.data(),256))finite=false;
  for(std::size_t i=0;i<256;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))finite=false;
  if(std::chrono::steady_clock::now()>deadline)abort.store(true,std::memory_order_release);
 }
 producer.join();CHECK(finite&&!abort.load()&&committed.load()==12&&threaded.latency()==0&&!threaded.fullRecallBusy());
 return EXIT_SUCCESS;
}

#include <PresetManager/PresetManager.h>
#include <EQEngine/AlignedAnalyzerPair.h>
#include <EQEngine/AnalyzerScheduler.h>
#include "AllocationProbe.h"
#include <atomic>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
using namespace synthyboy;
int main(){
 auto e=std::make_unique<plugin::EQEngine>();CHECK(e->prepare(48000));
 std::array<float,1024> l{},r{},el{},er{};
 // Sidechain monitor returns the actual filtered selected contribution, not detector gain.
 dsp::DynamicConfig dynamic;dynamic.enabled=true;dynamic.source=dsp::DetectorSource::External;dynamic.trigger=dsp::TriggerMode::Free;dynamic.placement=dsp::Placement::Side;dynamic.rangeDb=0;
 CHECK(e->configureDynamic(0,dynamic)&&!e->enqueueSidechainListen(24)&&e->enqueueSidechainListen(0));l.fill(.1f);r.fill(.1f);el.fill(.6f);er.fill(.2f);
 allocation_probe::start();const bool monitored=e->process(l.data(),r.data(),l.size(),el.data(),er.data());auto alloc=allocation_probe::stop();CHECK(monitored&&!alloc.allocations&&!alloc.deallocations);CHECK(std::abs(l.back()-.2)<1e-6&&std::abs(r.back()+.2)<1e-6);
 l.fill(.1f);r.fill(.1f);CHECK(e->process(l.data(),r.data(),l.size())&&l.back()==0&&r.back()==0);CHECK(e->enqueueSidechainListen(std::nullopt));l.fill(.1f);r.fill(.1f);CHECK(e->process(l.data(),r.data(),l.size())&&std::abs(l.back()-.1)<1e-6);
 // Sample-offset target scheduling. Immediate gain makes the exact boundary observable.
 CHECK(e->prepare(48000));plugin::OutputConfig output;output.outputGainDb=20*std::log10(2.);auto event=e->prepareOutputAutomation(32,output,0);CHECK(event);l.fill(.25f);r.fill(-.25f);
 allocation_probe::start();bool autoOK=e->processAutomated(l.data(),r.data(),128,&*event,1);alloc=allocation_probe::stop();CHECK(autoOK&&!alloc.allocations&&!alloc.deallocations);
 for(std::size_t i=0;i<128;++i){CHECK(std::abs(l[i]-(i<32?.25:.5))<1e-7&&r[i]==-l[i]);}
 auto outOfRange=e->prepareOutputAutomation(128,output);CHECK(outOfRange);l.fill(.25f);r.fill(-.25f);CHECK(!e->processAutomated(l.data(),r.data(),128,&*outOfRange,1)&&l[0]==.25f&&l[127]==.25f);
 dsp::BandConfig band;band.gain=6;auto one=e->prepareBandAutomation(64,0,band,80),two=e->prepareBandAutomation(100,0,band,80);CHECK(one&&two);std::array<plugin::EQEngine::AutomationEvent,2> overlap{*one,*two};CHECK(!e->processAutomated(l.data(),r.data(),256,overlap.data(),overlap.size())&&l[0]==.25f);
 auto other=std::make_unique<plugin::EQEngine>();CHECK(other->prepare(48000)&&e->prepare(48000));l.fill(.1f);r.fill(-.1f);auto a=l,b=r;
 auto whole=e->prepareBandAutomation(80,0,band,40),part=other->prepareBandAutomation(16,0,band,40);CHECK(whole&&part);CHECK(e->processAutomated(l.data(),r.data(),256,&*whole,1));CHECK(other->processAutomated(a.data(),b.data(),64,nullptr,0));CHECK(other->processAutomated(a.data()+64,b.data()+64,192,&*part,1));for(std::size_t i=0;i<256;++i){CHECK(a[i]==l[i]&&b[i]==r[i]);}
 // Non-hop-aligned input/output latency, no comparison of startup padding.
 plugin::AlignedAnalyzerPair pair(128,64,plugin::AnalyzerSource::PreLeft,plugin::AnalyzerSource::PostLeft,false,dsp::WindowFunction::Rectangular,37);std::size_t frames=0;bool matches=true;
 auto callback=[&](std::uint64_t end,const std::uint8_t* flags,std::size_t n){++frames;matches=matches&&end>=165&&n==65&&flags[8]==1;};
 auto fill=[&](plugin::AnalyzerPacket& p,std::uint64_t first){p.firstSample=first;for(std::size_t i=0;i<p.frames;++i){auto pos=first+i;p.preL[i]=static_cast<float>(.5*std::cos(2*dsp::pi*8*pos/128.));p.postL[i]=pos>=37?static_cast<float>(.5*std::cos(2*dsp::pi*8*(pos-37)/128.)):0.f;}};
 plugin::AnalyzerPacket p;fill(p,0);CHECK(pair.consume(p,-20,1e-8,callback)&&frames==0);fill(p,128);CHECK(pair.consume(p,-20,1e-8,callback)&&frames==2&&matches);fill(p,512);CHECK(pair.consume(p,-20,1e-8,callback)&&frames==2);
 // Spectral external bus is wired through the full engine.
 CHECK(e->prepare(48000));plugin::AdvancedConfig advanced;advanced.spectralFFT=128;advanced.spectral.externalSidechain=true;advanced.spectral.rangeDb=-12;advanced.spectral.thresholdDb=-35;advanced.spectral.ratio=100;advanced.spectral.attackMs=advanced.spectral.releaseMs=0;CHECK(e->configureAdvanced(advanced));
 auto energy=[&](bool external,bool loud){e->reset();double sum=0;for(int block=0;block<8;++block){for(std::size_t i=0;i<l.size();++i){l[i]=r[i]=static_cast<float>(.1*std::cos(2*dsp::pi*8*i/128.));el[i]=er[i]=loud?l[i]*10:0;}if(!e->process(l.data(),r.data(),l.size(),external?el.data():nullptr,external?er.data():nullptr))return -1.;if(block>=2)for(float x:l)sum+=x*x;}return sum;};
 const double silent=energy(true,false),loud=energy(true,true),missing=energy(false,false);CHECK(silent>0&&loud>0&&loud<silent*.12&&std::abs(silent-missing)<1e-8);
 // Analysis can follow per-packet latency changes and must reset its frame history.
 plugin::AlignedAnalyzerPair follower(128,64,plugin::AnalyzerSource::PreLeft,plugin::AnalyzerSource::PostLeft,false,dsp::WindowFunction::Rectangular,0,true);
 plugin::AlignedAnalyzerPair strict(128,64,plugin::AnalyzerSource::PreLeft,plugin::AnalyzerSource::PostLeft,true,dsp::WindowFunction::Rectangular);
 std::size_t count=0;bool valid=true;auto cb=[&](std::uint64_t end,const std::uint8_t* flags,std::size_t bins){++count;valid=valid&&bins==65&&flags[8]==1&&end>=128;};
 auto packetAt=[&](std::uint64_t first,unsigned latency,unsigned epoch){plugin::AnalyzerPacket p;p.firstSample=first;p.latencyKnown=true;p.latencySamples=latency;p.timelineEpoch=epoch;for(std::size_t i=0;i<p.frames;++i){const auto j=first+i;p.preL[i]=static_cast<float>(.5*std::cos(2*dsp::pi*8*j/128.));p.postL[i]=j>=latency?static_cast<float>(.5*std::cos(2*dsp::pi*8*(j-latency)/128.)):0.f;}return p;};
 auto packet=packetAt(0,0,1);CHECK(follower.consume(packet,-20,1e-8,cb)&&count==1&&valid);CHECK(strict.consume(packet,-20,1e-8,[](auto...){}));packet=packetAt(128,37,2);CHECK(follower.consume(packet,-20,1e-8,cb)&&count==1);CHECK(!strict.consume(packet,-20,1e-8,[](auto...){}));packet=packetAt(256,37,2);CHECK(follower.consume(packet,-20,1e-8,cb)&&count==3&&valid);
 // Live recall under a fixed external latency: everything but the settings that change the delay, which stay a request until a rebuild.
 plugin::PresetManager manager(48000,{},512);CHECK(manager.latency()==512);manager.configureAnalyzerStopped(true);
 l.fill(0);r.fill(0);l[0]=.25f;r[0]=-.25f;CHECK(manager.process(l.data(),r.data(),l.size()));CHECK(l[511]==0&&l[512]==.25f&&r[512]==-.25f&&l[513]==0);
 auto config=manager.state();config.advanced.spectralFFT=128;config.advanced.spectral.rangeDb=0;config.output.outputGainDb=6;config.limiter.enabled=true;config.limiter.lookaheadMs=1;config.limiter.ceilingDb=-1;config.limiter.thresholdDb=-1;CHECK(manager.commitLive(config)&&!manager.acceptsPaddedEdit());
 const auto level=[&]{for(int i=0;i<4;++i){l.fill(.1f);r.fill(-.1f);if(!manager.process(l.data(),r.data(),l.size()))return false;}return true;};
 allocation_probe::start();const bool recallOK=level();alloc=allocation_probe::stop();CHECK(recallOK&&!alloc.allocations&&!alloc.deallocations&&manager.acceptsPaddedEdit()&&manager.latency()==512);CHECK(std::abs(l.back()-.1*std::pow(10.,.3))<1e-6&&std::abs(r.back()+l.back())<1e-6);CHECK(manager.state().advanced.spectralFFT==128&&manager.running().advanced.spectralFFT==0&&manager.running().limiter.enabled);
 CHECK(manager.undoLive()&&level()&&std::abs(l.back()-.1)<1e-6);CHECK(manager.redoLive()&&level());plugin::EQTelemetry t;CHECK(manager.pollTelemetry(t)&&t.appliedTransactions==3&&t.latencySamples==512);
 // Independent analysis consumer + control owner + audio owner; no engine pointer shared with analyzer.
 plugin::PresetManager concurrent(48000,{},256);concurrent.configureAnalyzerStopped(true);plugin::AnalyzerScheduler scheduler(128,64,plugin::AnalyzerSource::PostLeft);std::atomic<unsigned> received{0};CHECK(scheduler.start(concurrent,16,std::chrono::milliseconds(1),[&](auto...){received.fetch_add(1,std::memory_order_relaxed);}));
 std::atomic<bool> done{false},cancel{false};std::atomic<unsigned> accepted{0};std::thread producer([&]{for(unsigned i=0;i<32&&!cancel.load(std::memory_order_acquire);++i){plugin::PluginConfig c;c.output.outputGainDb=i%2?3:0;c.ditherBits=i%2?16:0;while(!concurrent.commitLive(c)&&!cancel.load(std::memory_order_acquire))std::this_thread::yield();if(!cancel.load(std::memory_order_acquire))++accepted;}done.store(true,std::memory_order_release);});
 bool finite=true;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);do{l.fill(.1f);r.fill(-.1f);if(!concurrent.process(l.data(),r.data(),512))finite=false;for(std::size_t i=0;i<512;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))finite=false;concurrent.pollTelemetry(t);if(std::chrono::steady_clock::now()>deadline){cancel.store(true,std::memory_order_release);break;}}while(!done.load(std::memory_order_acquire));producer.join();
 for(int i=0;i<4;++i){l.fill(.1f);r.fill(-.1f);CHECK(concurrent.process(l.data(),r.data(),512));concurrent.pollTelemetry(t);}const auto analysisDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(!received.load()&&std::chrono::steady_clock::now()<analysisDeadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));scheduler.stop();CHECK(finite&&!cancel.load()&&accepted.load()==32&&t.appliedTransactions==32&&received.load()>0&&!scheduler.failed());
 return EXIT_SUCCESS;
}

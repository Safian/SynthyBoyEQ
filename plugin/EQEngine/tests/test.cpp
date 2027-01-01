#include <EQEngine/AnalyzerScheduler.h>
#include <EQEngine/AlignedAnalyzerPair.h>
#include <EQEngine/EQEngine.h>
#include <EQEngine/AnalyzerWorker.h>
#include "AllocationProbe.h"
#include <memory>
#include <array>
#include <iostream>
#include <cstdlib>
#include <cmath>
#include <thread>
#include <atomic>
#include <limits>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy;plugin::EQEngine e;CHECK(e.prepare(48000));dsp::BandConfig b;b.gain=6;CHECK(e.bands().configure(0,b));std::array<float,48000> l{},r{};const auto level=[&](std::size_t from,std::size_t to){double sum=0;for(auto i=from;i<to;++i)sum+=double(l[i])*l[i];return std::sqrt(2*sum/double(to-from));};for(std::size_t i=0;i<l.size();++i)l[i]=r[i]=.1f*std::sin(2*dsp::pi*1000*i/48000);CHECK(e.process(l.data(),r.data(),l.size()));double peak=0;for(std::size_t i=47040;i<l.size();++i)CHECK(l[i]==r[i]);CHECK(std::abs(level(47040,48000)-.1*std::pow(10.,6./20))<1e-7);plugin::OutputConfig out;out.bypass=true;CHECK(e.configureOutput(out));l[0]=.2f;r[0]=-.5f;CHECK(e.process(l.data(),r.data(),1));CHECK(l[0]==.2f&&r[0]==-.5f);CHECK(e.bands().remove(0));out.bypass=false;out.width=0;out.outputGainDb=6;CHECK(e.configureOutput(out));l[0]=1;r[0]=0;CHECK(e.process(l.data(),r.data(),1));CHECK(std::abs(l[0]-.5*std::pow(10.,6./20))<1e-7&&l[0]==r[0]);CHECK(!e.process(l.data(),l.data(),1));
 CHECK(e.prepare(48000));b={};b.gain=6;CHECK(e.enqueueBand(0,b));CHECK(!e.enqueueBand(24,b));b.frequency=48000;CHECK(!e.enqueueBand(0,b));
 // The first sample is nearly dry; the steady-state reaches the requested response.
 for(std::size_t i=0;i<l.size();++i)l[i]=r[i]=.1f*std::cos(2*dsp::pi*1000*i/48000);
 CHECK(e.process(l.data(),r.data(),l.size()));CHECK(std::abs(l[0]-.1)<.001);CHECK(std::abs(level(47040,48000)-.1*std::pow(10.,6./20))<1e-7);
 plugin::EQTelemetry t;CHECK(e.pollTelemetry(t));CHECK(t.block==1&&t.acceptedCommands==1&&t.appliedBandChanges==1);CHECK(t.outputPeak>.19f);
 CHECK(e.enqueueRemove(0));out={};out.bypass=true;CHECK(e.enqueueOutput(out));for(auto& x:l)x=.2f;for(auto& x:r)x=-.3f;CHECK(e.process(l.data(),r.data(),l.size()));CHECK(l.back()==.2f&&r.back()==-.3f);
 CHECK(e.prepare(48000));for(int i=0;i<128;++i)CHECK(e.enqueueRemove(0));CHECK(!e.enqueueRemove(0));CHECK(e.process(l.data(),r.data(),256));CHECK(e.pollTelemetry(t));CHECK(t.acceptedCommands==32&&t.appliedBandChanges==1);
 // Concurrent producer/audio stress: invalid input and overflow never produce nonfinite output.
 CHECK(e.prepare(48000));std::atomic<bool> done{false};std::thread producer([&]{for(int i=0;i<10000;++i){dsp::BandConfig c;c.frequency=100+i%10000;c.gain=(i%25)-12;while(!e.enqueueBand(i%24,c))std::this_thread::yield();}done.store(true,std::memory_order_release);});
 bool finite=true;do {for(std::size_t i=0;i<256;++i){l[i]=.1f;r[i]=-.1f;}if(!e.process(l.data(),r.data(),256))finite=false;for(std::size_t i=0;i<256;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))finite=false;e.pollTelemetry(t);}while(!done.load(std::memory_order_acquire));producer.join();for(int i=0;i<10;++i){e.process(l.data(),r.data(),256);e.pollTelemetry(t);}CHECK(finite&&t.acceptedCommands==10000);CHECK(t.appliedBandChanges>0&&t.appliedBandChanges<=10000);

 CHECK(e.prepare(48000));dsp::DynamicConfig dc;dc.enabled=true;dc.source=dsp::DetectorSource::External;dc.trigger=dsp::TriggerMode::Free;dc.rangeDb=-6;dc.thresholdDb=-30;dc.kneeDb=0;dc.attackMs=0;CHECK(e.configureDynamic(0,dc));std::array<float,48000> ext;ext.fill(1);for(std::size_t i=0;i<l.size();++i)l[i]=r[i]=.1f*std::cos(2*dsp::pi*1000*i/48000);CHECK(e.process(l.data(),r.data(),l.size(),ext.data(),ext.data()));peak=0;for(std::size_t i=47000;i<l.size();++i)peak=std::max(peak,std::abs(static_cast<double>(l[i])));CHECK(std::abs(peak-.1*std::pow(10.,-6./20))<1e-7);CHECK(e.pollTelemetry(t)&&std::abs(t.dynamic[0].appliedGainDb+6)<1e-9);
 CHECK(e.process(l.data(),r.data(),256));CHECK(e.pollTelemetry(t)&&t.dynamic[0].externalMissing);CHECK(!e.process(l.data(),r.data(),256,ext.data(),nullptr));

 CHECK(e.prepare(48000));dsp::LimiterConfig lc;lc.enabled=true;lc.thresholdDb=lc.ceilingDb=-6;lc.lookaheadMs=1;CHECK(e.configureLimiter(lc)&&e.latency()==48);l.fill(2);r.fill(-2);CHECK(e.process(l.data(),r.data(),256));for(int i=0;i<256;++i)CHECK(std::abs(l[i])<.502&&std::abs(r[i])<.502);CHECK(e.pollTelemetry(t)&&t.latencySamples==48&&t.limiter.leftReductionDb<0);

 // Actual composed chain: linear-phase static path + spectral reconstruction + limiter.
 CHECK(e.prepare(48000));plugin::AdvancedConfig adv;adv.linearPhaseTaps=65;adv.spectralFFT=128;adv.spectral.rangeDb=0;CHECK(e.configureAdvanced(adv));lc={};lc.enabled=true;lc.thresholdDb=lc.ceilingDb=0;lc.mode=dsp::LimiterMode::TruePeak;lc.lookaheadMs=1;CHECK(e.configureLimiter(lc));const auto delay=e.latency();CHECK(delay==32+128+48+dsp::TruePeakInterpolator::support);CHECK(!e.enqueueBand(0,{}));CHECK(!e.enqueueRemove(0));l.fill(0);r.fill(0);l[0]=.1f;r[0]=-.2f;CHECK(e.process(l.data(),r.data(),1024));for(std::size_t i=0;i<1024;++i){CHECK(std::abs(l[i]-(i==delay?.1f:0.f))<1e-7);CHECK(std::abs(r[i]-(i==delay?-.2f:0.f))<1e-7);}CHECK(e.pollTelemetry(t)&&t.latencySamples==delay);
 e.reset();out={};out.bypass=true;CHECK(e.configureOutput(out));l.fill(0);r.fill(0);l[0]=2;r[0]=-3;CHECK(e.process(l.data(),r.data(),1024));for(std::size_t i=0;i<1024;++i){CHECK(l[i]==(i==delay?2.f:0.f));CHECK(r[i]==(i==delay?-3.f:0.f));}
 // Linear phase mode actually replaces the static IIR response; not an extra IIR cascade.
 CHECK(e.prepare(48000));b={};b.gain=6;CHECK(e.bands().configure(0,b));adv={};adv.linearPhaseTaps=513;CHECK(e.configureAdvanced(adv)&&e.linearPhase());for(std::size_t i=0;i<l.size();++i)l[i]=r[i]=.1f*std::cos(2*dsp::pi*1000*i/48000);CHECK(e.process(l.data(),r.data(),l.size()));peak=0;for(std::size_t i=47000;i<l.size();++i)peak=std::max(peak,std::abs(static_cast<double>(l[i])));CHECK(std::abs(peak-.1*std::pow(10.,.3))<.003);adv.linearPhaseTaps=0;CHECK(e.configureAdvanced(adv)&&e.enqueueBand(0,b));
 // Nontrivial combined stages, block partition invariance, and tracked C++ allocation/deallocation.
 auto a=std::make_unique<plugin::EQEngine>();auto z=std::make_unique<plugin::EQEngine>();
 adv={};adv.linearPhaseTaps=65;adv.spectralFFT=128;adv.spectral.rangeDb=-6;adv.spectral.stereoLink=true;adv.spectral.autoTiming=true;adv.spectral.autoThreshold=true;adv.spectral.autoRange=true;adv.spectral.thresholdDb=-40;adv.character=dsp::CharacterMode::Warm;adv.oversampling=4;
 for(auto* engine:{a.get(),z.get()}){CHECK(engine->prepare(48000));CHECK(engine->bands().configure(0,b));CHECK(engine->configureAdvanced(adv));CHECK(engine->configureLimiter(lc));dc.enabled=true;dc.autoTiming=true;dc.source=dsp::DetectorSource::External;CHECK(engine->configureDynamic(0,dc));}
 constexpr std::size_t n=2048;std::array<float,n> al{},ar{},zl{},zr{},el{},er{};for(std::size_t i=0;i<n;++i){al[i]=zl[i]=.6f*std::sin(.13*i);ar[i]=zr[i]=.5f*std::cos(.17*i);el[i]=er[i]=.7f;}
 allocation_probe::start();const bool ok=a->process(al.data(),ar.data(),n,el.data(),er.data());const auto allocations=allocation_probe::stop();CHECK(ok&&allocations.allocations==0&&allocations.deallocations==0);
 for(std::size_t i=0;i<n;){const auto k=std::min(n-i,1+i%137);CHECK(z->process(zl.data()+i,zr.data()+i,k,el.data()+i,er.data()+i));i+=k;}
 for(std::size_t i=0;i<n;++i)CHECK(std::isfinite(al[i])&&std::isfinite(ar[i])&&al[i]==zl[i]&&ar[i]==zr[i]);
 // Analysis transport: packet cadence independent of callback boundaries, FFT on consumer only.
 CHECK(e.prepare(48000));e.configureAnalyzerStopped(true);plugin::AnalyzerPacket packet;
 plugin::AnalyzerWorker worker(256,128,plugin::AnalyzerSource::PreLeft);std::size_t frames=0;double bin=0;CHECK(worker.configureDisplay(48000,0));worker.display().peakHold(true);
 for(std::size_t i=0;i<512;++i){l[i]=.5f*std::cos(2*dsp::pi*8*i/256);r[i]=0;}
 CHECK(e.process(l.data(),r.data(),73));CHECK(!e.pollAnalyzer(packet));CHECK(e.process(l.data()+73,r.data()+73,439));
 std::size_t packets=0;while(e.pollAnalyzer(packet)){CHECK(packet.firstSample==packets*128);++packets;CHECK(worker.consume(packet,[&](std::uint64_t, const double* amplitude,const double*,std::size_t){++frames;bin=amplitude[8];}));}
 CHECK(packets==4&&frames==3&&std::abs(bin-.5)<1e-6);
 std::array<double,129> displayed{};CHECK(worker.display().copyDb(displayed.data(),displayed.size(),48000));CHECK(std::abs(displayed[8]-20*std::log10(.5))<1e-5);
 worker.display().freeze(true);packet.firstSample=512;packet.preL.fill(0);CHECK(worker.consume(packet,[](auto...){ }));CHECK(worker.display().copyDb(displayed.data(),displayed.size(),48000)&&std::abs(displayed[8]-20*std::log10(.5))<1e-5);worker.display().freeze(false);
 worker.select(plugin::AnalyzerSource::ExternalLeft);CHECK(!worker.consume(packet,[](auto...){ }));
 e.configureAnalyzerStopped(true);l.fill(0);r.fill(0);allocation_probe::start();const bool tapped=e.process(l.data(),r.data(),128*40);const auto tapAlloc=allocation_probe::stop();CHECK(tapped&&tapAlloc.allocations==0&&tapAlloc.deallocations==0);
 packets=0;while(e.pollAnalyzer(packet))++packets;CHECK(packets==32);CHECK(e.process(l.data(),r.data(),128));CHECK(e.pollAnalyzer(packet)&&packet.firstSample==128*40);
  // Availability changes and dropped partial packets create detectable discontinuities.
 plugin::AnalyzerTap tap;tap.configureStopped(true);for(unsigned i=0;i<50;++i)tap.push(1,2,3,4,0,0,false);for(unsigned i=0;i<128;++i)tap.push(1,2,3,4,5,6,true);
 CHECK(tap.poll(packet)&&packet.firstSample==50&&packet.externalAvailable&&packet.externalR[127]==6);
 // FIR-based continuous cut/Brickwall paths must actually process audio, never silently fall back to integer IIR.
 auto measure=[&](double frequency){e.reset();constexpr std::size_t count=6144;for(std::size_t i=0;i<count;++i)l[i]=r[i]=static_cast<float>(std::cos(2*dsp::pi*frequency*i/48000));if(!e.process(l.data(),r.data(),count))return -1.;double power=0,reference=0;for(std::size_t i=3072;i<count;++i){power+=l[i]*l[i];const double x=std::cos(2*dsp::pi*frequency*i/48000);reference+=x*x;}return std::sqrt(power/reference);};
 CHECK(e.prepare(48000)&&e.bands().setLinearDesignOnlyStopped(true));b={};b.type=dsp::FilterType::HighCut;b.frequency=4000;b.cutSlope=15.5;CHECK(e.bands().configure(0,b));l[0]=r[0]=1;CHECK(!e.process(l.data(),r.data(),1));adv={};adv.linearPhaseTaps=513;CHECK(e.configureAdvanced(adv));CHECK(e.latency()==256);
 for(double f:{2000.,8000.}){const auto target=dsp::cutMagnitudeTarget(48000,4000,f,15.5,dsp::CutDirection::LowPass);CHECK(target&&std::abs(measure(f)-*target)<.015);}
 b.brickwall=true;CHECK(e.bands().configure(0,b)&&e.configureAdvanced(adv));CHECK(measure(2000)>.99&&measure(8000)<.01);adv.linearPhaseTaps=0;CHECK(!e.configureAdvanced(adv));
 CHECK(e.prepare(48000));b={};b.type=dsp::FilterType::HighCut;b.frequency=12000;b.cutSlope=6;CHECK(e.bands().configure(0,b));adv={};adv.naturalPhaseTaps=255;CHECK(e.configureAdvanced(adv)&&e.naturalPhase()&&e.latency()==64);CHECK(std::abs(measure(20000)-1/std::sqrt(1+25/9.))<.003);CHECK(!e.enqueueBand(0,b));
 // Live static transaction barrier preserves FIFO order and applies bank and output together.
 CHECK(e.prepare(48000));b={};b.gain=3;CHECK(e.enqueueBand(0,b));std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity> tx{};b.gain=6;tx[0]=b;out={};out.outputGainDb=6;CHECK(e.enqueueStaticTransaction(tx,out));auto invalid=tx;invalid[0]->frequency=48000;CHECK(!e.enqueueStaticTransaction(invalid,out));plugin::OutputConfig later;CHECK(e.enqueueOutput(later));
 l.fill(.1f);r.fill(.1f);CHECK(e.process(l.data(),r.data(),64));CHECK(e.pollTelemetry(t)&&t.acceptedCommands==2&&t.appliedTransactions==0);CHECK(e.process(l.data(),r.data(),256));CHECK(e.pollTelemetry(t)&&t.appliedTransactions==0);
 for(std::size_t i=0;i<2048;++i)l[i]=r[i]=.1f*std::cos(2*dsp::pi*1000*i/48000);
 allocation_probe::start();const bool committed=e.process(l.data(),r.data(),2048);const auto txAlloc=allocation_probe::stop();CHECK(committed&&txAlloc.allocations==0&&txAlloc.deallocations==0);CHECK(e.pollTelemetry(t)&&t.acceptedCommands==2&&t.appliedTransactions==1&&t.rejectedTransactions==0);
 CHECK(std::abs(level(1808,2048)-.1*std::pow(10.,.6))<1e-6);CHECK(e.process(l.data(),r.data(),256));CHECK(e.pollTelemetry(t)&&t.acceptedCommands==3);
 CHECK(e.prepare(48000));for(int i=0;i<4;++i)CHECK(e.enqueueStaticTransaction(tx,out));CHECK(!e.enqueueStaticTransaction(tx,out));for(int i=0;i<4;++i){l.fill(.01f);r.fill(.01f);CHECK(e.process(l.data(),r.data(),256));}CHECK(e.pollTelemetry(t)&&t.appliedTransactions==4&&t.rejectedTransactions==0);
 // Concurrent transaction producer and audio owner (one producer, one consumer).
 CHECK(e.prepare(48000));done.store(false,std::memory_order_relaxed);std::thread txProducer([&]{for(int i=0;i<256;++i){auto next=tx;next[0]->gain=(i%21)-10;while(!e.enqueueStaticTransaction(next,out))std::this_thread::yield();}done.store(true,std::memory_order_release);});
 finite=true;do {for(std::size_t i=0;i<256;++i){l[i]=.1f;r[i]=-.1f;}if(!e.process(l.data(),r.data(),256))finite=false;for(std::size_t i=0;i<256;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))finite=false;e.pollTelemetry(t);}while(!done.load(std::memory_order_acquire));txProducer.join();for(int i=0;i<10;++i){l.fill(.1f);r.fill(.1f);CHECK(e.process(l.data(),r.data(),256));e.pollTelemetry(t);}CHECK(finite&&t.appliedTransactions==256&&t.rejectedTransactions==0);
CHECK(e.prepare(48000));e.configureAnalyzerStopped(true);plugin::AnalyzerWorker bounded(128,128,plugin::AnalyzerSource::PreLeft);std::size_t callbacks=0;l.fill(.2f);r.fill(.2f);CHECK(e.process(l.data(),r.data(),512));auto onFrame=[&](auto...){++callbacks;};CHECK(bounded.drain(e,0,onFrame)==0&&callbacks==0);CHECK(bounded.drain(e,2,onFrame)==2&&callbacks==2);CHECK(bounded.drain(e,8,onFrame)==2&&callbacks==4);CHECK(bounded.drain(e,8,onFrame)==0);
// Live input-region audition; normal EQ keeps running under the monitor.
CHECK(e.prepare(48000));b={};b.gain=6;b.placement=dsp::Placement::Left;CHECK(e.bands().configure(0,b));CHECK(e.enqueueAudition(b));
for(std::size_t i=0;i<4096;++i)l[i]=r[i]=static_cast<float>(.2*std::cos(2*dsp::pi*1000*i/48000));
allocation_probe::start();const bool auditioned=e.process(l.data(),r.data(),4096);const auto auditionAlloc=allocation_probe::stop();CHECK(auditioned&&auditionAlloc.allocations==0&&auditionAlloc.deallocations==0);
for(std::size_t i=3072;i<4096;++i)CHECK(r[i]==0);CHECK(std::abs(level(3088,4096)-.2)<1e-7);
CHECK(e.enqueueAudition(std::nullopt));for(std::size_t i=0;i<4096;++i)l[i]=r[i]=static_cast<float>(.2*std::cos(2*dsp::pi*1000*i/48000));CHECK(e.process(l.data(),r.data(),4096));CHECK(std::abs(level(3088,4096)-.2*std::pow(10.,.3))<1e-6&&std::abs(r[4080]-.2)<1e-6);
// Aligned pairs compare only same-timestamp frames and reset on missing buses.
plugin::AlignedAnalyzerPair pair(128,64,plugin::AnalyzerSource::PreLeft,plugin::AnalyzerSource::ExternalLeft,false,dsp::WindowFunction::Rectangular);plugin::AnalyzerPacket paired;paired.externalAvailable=true;for(std::size_t i=0;i<128;++i)paired.preL[i]=paired.externalL[i]=static_cast<float>(.5*std::cos(2*dsp::pi*8*i/128));std::size_t compared=0;bool matches=true;auto compare=[&](std::uint64_t end,const std::uint8_t* flags,std::size_t bins){++compared;matches=matches&&end>=128&&bins==65&&flags[8]==1&&flags[0]==0;};CHECK(pair.consume(paired,-25,3,compare)&&compared==1&&matches);paired.firstSample=128;paired.externalAvailable=false;CHECK(!pair.consume(paired,-25,3,compare)&&compared==1);paired.externalAvailable=true;paired.firstSample=256;CHECK(pair.consume(paired,-25,3,compare)&&compared==2&&matches);paired.firstSample=384;paired.externalL[127]=NAN;CHECK(!pair.consume(paired,-25,3,compare)&&compared==2);bool rejected=false;try{plugin::AlignedAnalyzerPair unsafe(128,64,plugin::AnalyzerSource::PreLeft,plugin::AnalyzerSource::PostLeft);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
// Real host scheduler owns the single consumer, joins on stop and reports callback failures.
CHECK(e.prepare(48000));e.configureAnalyzerStopped(true);plugin::AnalyzerScheduler scheduler(128,128,plugin::AnalyzerSource::PreLeft);std::atomic<unsigned> received{0};CHECK(scheduler.configureStopped(plugin::AnalyzerSource::PreLeft,48000,0));auto cb=[&](std::uint64_t,const double*,const double*,std::size_t){received.fetch_add(1,std::memory_order_relaxed);};CHECK(!scheduler.start(e,0,std::chrono::milliseconds(1),cb));CHECK(scheduler.start(e,4,std::chrono::milliseconds(1),cb));CHECK(!scheduler.start(e,4,std::chrono::milliseconds(1),cb)&&!scheduler.configureStopped(plugin::AnalyzerSource::PostLeft,48000,0));l.fill(.1f);r.fill(.2f);CHECK(e.process(l.data(),r.data(),512));const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(received.load()<4&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));scheduler.stop();CHECK(received.load()==4&&!scheduler.failed());CHECK(scheduler.start(e,4,std::chrono::milliseconds(1),[](auto...){throw std::runtime_error("test");}));CHECK(e.process(l.data(),r.data(),128));const auto failDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(!scheduler.failed()&&std::chrono::steady_clock::now()<failDeadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));scheduler.stop();CHECK(scheduler.failed());
// Dynamic bank is prepared on control, applied on audio, and crossfaded without allocation.
CHECK(e.prepare(48000));std::array<std::optional<dsp::DynamicConfig>,dsp::ParametricEQ::capacity> dynBank{};dc={};dc.enabled=true;dc.trigger=dsp::TriggerMode::Free;dc.attackMs=0;dc.releaseMs=0;dc.thresholdDb=-30;dc.ratio=10;dc.kneeDb=0;dc.rangeDb=-6;dynBank[0]=dc;tx={};out={};CHECK(e.enqueueLiveTransaction(tx,out,&dynBank));auto invalidDyn=dynBank;invalidDyn[0]->q=-1;CHECK(!e.enqueueLiveTransaction(tx,out,&invalidDyn));
for(std::size_t i=0;i<4096;++i){l[i]=r[i]=static_cast<float>(std::cos(2*dsp::pi*1000*i/48000));}
allocation_probe::start();const bool dynApplied=e.process(l.data(),r.data(),4096);const auto dynAlloc=allocation_probe::stop();CHECK(dynApplied&&dynAlloc.allocations==0&&dynAlloc.deallocations==0);CHECK(e.pollTelemetry(t)&&t.appliedTransactions==1&&t.dynamic[0].appliedGainDb<-5.9);dynBank[0].reset();CHECK(e.enqueueLiveTransaction(tx,out,&dynBank));l.fill(.2f);r.fill(-.2f);CHECK(e.process(l.data(),r.data(),512));CHECK(l[511]==.2f&&r[511]==-.2f);
// Concurrent dynamic-bank transactions use the same ordered SPSC barrier.
CHECK(e.prepare(48000));dynBank[0]=dc;done.store(false,std::memory_order_relaxed);
std::thread dynamicProducer([&]{for(int i=0;i<64;++i){auto next=dynBank;next[0]->rangeDb=-1.-(i%12);while(!e.enqueueLiveTransaction(tx,out,&next))std::this_thread::yield();}done.store(true,std::memory_order_release);});
finite=true;do{for(std::size_t i=0;i<512;++i){l[i]=.1f;r[i]=-.1f;}if(!e.process(l.data(),r.data(),512))finite=false;for(std::size_t i=0;i<512;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))finite=false;e.pollTelemetry(t);}while(!done.load(std::memory_order_acquire));dynamicProducer.join();
for(int i=0;i<8;++i){l.fill(.1f);r.fill(-.1f);CHECK(e.process(l.data(),r.data(),512));e.pollTelemetry(t);}CHECK(finite&&t.appliedTransactions==64&&t.rejectedTransactions==0);
 // NaN/Inf on main input or external sidechain must keep outputs finite and recover on finite audio.
 CHECK(e.prepare(48000));adv={};adv.linearPhaseTaps=129;adv.spectralFFT=128;adv.spectral.rangeDb=-6;adv.spectral.thresholdDb=-40;CHECK(e.configureAdvanced(adv));
 dc={};dc.enabled=true;dc.source=dsp::DetectorSource::External;dc.trigger=dsp::TriggerMode::Free;dc.rangeDb=-6;dc.thresholdDb=-30;dc.kneeDb=0;dc.attackMs=0;CHECK(e.configureDynamic(0,dc));
 std::array<float,512> nl{},nr{},neL{},neR{};nl.fill(.2f);nr.fill(-.2f);neL.fill(.5f);neR.fill(.5f);
 neL[10]=std::numeric_limits<float>::quiet_NaN();neR[11]=std::numeric_limits<float>::infinity();
 nl[20]=std::numeric_limits<float>::quiet_NaN();nr[21]=-std::numeric_limits<float>::infinity();
 CHECK(e.process(nl.data(),nr.data(),nl.size(),neL.data(),neR.data()));
 for(std::size_t i=0;i<nl.size();++i)CHECK(std::isfinite(nl[i])&&std::isfinite(nr[i]));
 double recPeak=0;for(int k=0;k<4;++k){nl.fill(.2f);nr.fill(-.2f);neL.fill(0.f);neR.fill(0.f);CHECK(e.process(nl.data(),nr.data(),nl.size(),neL.data(),neR.data()));for(std::size_t i=0;i<nl.size();++i){CHECK(std::isfinite(nl[i])&&std::isfinite(nr[i]));recPeak=std::max(recPeak,std::abs(double(nl[i])));}}
 CHECK(recPeak>.05);

 // Sub-block boundary invariance with enabled dynamic band, NaN at non-aligned offset, no allocations.
 for(std::size_t len:{1u,17u,32u,33u,128u}){
  CHECK(e.prepare(48000));dc={};dc.enabled=true;dc.source=dsp::DetectorSource::External;dc.trigger=dsp::TriggerMode::Free;dc.rangeDb=-6;dc.thresholdDb=-30;dc.kneeDb=0;dc.attackMs=0;CHECK(e.configureDynamic(0,dc));
  std::array<float,128> sl{},sr{},se{};se.fill(.5f);
  for(int k=0;k<4;++k){sl.fill(.2f);sr.fill(-.2f);if(k==1&&len>19){sl[19]=std::numeric_limits<float>::quiet_NaN();se[19]=std::numeric_limits<float>::infinity();}
   allocation_probe::start();const bool okb=e.process(sl.data(),sr.data(),len,se.data(),se.data());const auto al2=allocation_probe::stop();CHECK(okb&&al2.allocations==0&&al2.deallocations==0);
   for(std::size_t i=0;i<len;++i)CHECK(std::isfinite(sl[i])&&std::isfinite(sr[i]));se.fill(.5f);}
  sl.fill(.2f);sr.fill(-.2f);CHECK(e.process(sl.data(),sr.data(),len,se.data(),se.data()));for(std::size_t i=0;i<len;++i)CHECK(std::isfinite(sl[i]));
 }
 // Solo and Sidechain Listen switch on and off without a step while a stage behind the monitor adds latency.
 for(bool sidechain:{false,true}){
  CHECK(e.prepare(48000));adv={};adv.spectralFFT=2048;adv.spectral.rangeDb=0;
  b={};b.frequency=600;b.q=2;b.gain=6;CHECK(e.bands().configure(0,b));
  dsp::DynamicConfig dc;dc.enabled=true;dc.frequency=600;dc.rangeDb=0;CHECK(e.configureDynamic(0,dc)&&e.configureAdvanced(adv));
  std::vector<double> out;std::size_t t=0;
  const auto run=[&](int blocks){for(int k=0;k<blocks;++k){std::array<float,128> x{},y{};for(auto& v:x)v=static_cast<float>(.3*std::sin(2*dsp::pi*200*double(t++)/48000));y=x;if(!e.process(x.data(),y.data(),x.size()))return false;out.insert(out.end(),x.begin(),x.end());}return true;};
  const auto curvature=[&](std::size_t from){double worst=0;for(auto i=from;i<out.size();++i)worst=std::max(worst,std::abs(out[i]-2*out[i-1]+out[i-2]));return worst;};
  CHECK(run(200));const auto steady=curvature(out.size()-8000);
  auto from=out.size();CHECK(sidechain?e.enqueueSidechainListen(0):e.enqueueAudition(b));CHECK(run(100));CHECK(curvature(from)<30*steady);
  double heard=0;for(auto i=out.size()-4000;i<out.size();++i)heard=std::max(heard,std::abs(out[i]));CHECK(heard<.2);
  from=out.size();CHECK(sidechain?e.enqueueSidechainListen(std::nullopt):e.enqueueAudition(std::nullopt));CHECK(run(100));CHECK(curvature(from)<30*steady);
 }

 // The engine hands each dynamic stage the gain its static band has after Gain Scale: a full Range of the opposite gain is flat.
 {
  CHECK(e.prepare(48000)&&e.configureGainScaleStopped(50));
  std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity> bands{};std::array<std::optional<dsp::DynamicConfig>,dsp::ParametricEQ::capacity> dynamics{};
  bands[0]=dsp::BandConfig{};bands[0]->gain=12;bands[0]->q=1;
  dynamics[0]=dsp::DynamicConfig{};dynamics[0]->enabled=true;dynamics[0]->trigger=dsp::TriggerMode::Free;dynamics[0]->q=1;dynamics[0]->rangeDb=-6;dynamics[0]->thresholdDb=-80;dynamics[0]->ratio=100;dynamics[0]->kneeDb=0;dynamics[0]->attackMs=0;dynamics[0]->releaseMs=5000;
  CHECK(e.enqueueLiveTransaction(bands,plugin::OutputConfig{},&dynamics));
  std::array<float,9600> a{},b{};for(std::size_t n=0;n<a.size();++n)a[n]=b[n]=.1f*static_cast<float>(std::sin(2*dsp::pi*1600*n/48000));const auto in=a;
  CHECK(e.process(a.data(),b.data(),a.size()));
  for(std::size_t n=4800;n<a.size();++n)CHECK(std::abs(a[n]-in[n])<1e-4f);
  // A type without a dynamic form keeps its stored switch and runs without the dynamic stage.
  bands[0]->type=dynamics[0]->type=dsp::FilterType::Notch;CHECK(e.enqueueLiveTransaction(bands,plugin::OutputConfig{},&dynamics)&&e.process(a.data(),b.data(),a.size()));
 }
 // A band carried by its dynamic stage: switched on and off below its threshold in the middle of the sound it changes nothing, by
 // transaction and by band event, and the band still takes edits.
 for(double link:{100.,0.}){
  auto plain=std::make_unique<plugin::EQEngine>(),moving=std::make_unique<plugin::EQEngine>();CHECK(plain->prepare(48000)&&moving->prepare(48000));
  std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity> bands{};std::array<std::optional<dsp::DynamicConfig>,dsp::ParametricEQ::capacity> off{},on{};
  for(int i=0;i<3;++i){auto& b=bands[i].emplace();b.type=i?dsp::FilterType::Bell:dsp::FilterType::LowShelf;b.frequency=100*std::pow(8.,i);b.gain=8;b.cutSlope=i==2?0:96;
   auto& d=on[i].emplace();d.type=b.type;d.frequency=b.frequency;d.enabled=true;d.thresholdDb=0;d.kneeDb=0;d.stereoLink=link;}
  double worst=0;std::size_t t=0;
  const auto run=[&](int blocks,const plugin::EQEngine::AutomationEvent* event=nullptr){
   for(int k=0;k<blocks;++k){
    std::array<float,128> a{},b{},x{},y{};for(int i=0;i<128;++i,++t){a[i]=x[i]=float(.02*std::sin(.013*double(t))+.02*std::sin(.3*double(t)));b[i]=y[i]=float(.03*std::sin(.02*double(t)));}
    if(!plain->process(a.data(),b.data(),128)||!(event?moving->processAutomated(x.data(),y.data(),128,event,1):moving->process(x.data(),y.data(),128)))return false;
    event=nullptr;for(int i=0;i<128;++i)worst=std::max({worst,double(std::abs(a[i]-x[i])),double(std::abs(b[i]-y[i]))});
   }
   return true;
  };
  CHECK(plain->enqueueLiveTransaction(bands,{},&off)&&moving->enqueueLiveTransaction(bands,{},&off)&&run(100));
  CHECK(moving->enqueueLiveTransaction(bands,{},&on)&&run(100)&&moving->enqueueLiveTransaction(bands,{},&off)&&run(200)&&moving->enqueueLiveTransaction(bands,{},&on)&&run(100)&&worst<2e-6);
  // The same band again as an event leaves it as it is.
  const auto same=moving->prepareBandAutomation(5,1,bands[1]);CHECK(same&&run(20,&*same)&&worst<2e-6);
  // Another gain ends the carrying: the stage goes on behind the new static band.
  bands[1]->gain=-5;const auto other=moving->prepareBandAutomation(5,1,bands[1]);CHECK(other&&plain->enqueueLiveTransaction(bands,{},&off)&&run(200,&*other));
  worst=0;CHECK(run(100)&&worst<2e-6);
 }
 return EXIT_SUCCESS;}

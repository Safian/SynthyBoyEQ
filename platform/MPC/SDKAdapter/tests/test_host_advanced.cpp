// Advanced host settings (HostAdvanced.h, StoppedSwap.h, AutoGainMeasure.h) and the signal chain paths they switch on.
// Each new function is proven on audio: brickwall slope, listen of the detector signal, M/S monitor, oversampling latency report,
// spectral dynamics, dither, gain scale, auto gain, live edits of a linear-phase configuration.
#include <SDKAdapter/HostParams.h>
#include <SDKAdapter/StoppedSwap.h>
#include <SDKAdapter/AutoGainMeasure.h>
#include <iostream>
#include <thread>
#include <atomic>
#include <cmath>
#include <vector>
using namespace synthyboy;
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": "#x"\n";return 1;}}while(0)
namespace {
constexpr double fs=48000,kPi=3.14159265358979323846;
using Engine=plugin::EQEngine;
// RMS of channel `channel` over the last `measure` samples of a run of `total` samples of a two-channel signal (amp * sin at hz on the left, `rightSign` * that on the right).
struct Result {double left=0,right=0;bool ok=true;std::vector<float> l;};
Result run(Engine& e,double hz,double amp,double rightSign,std::size_t total=14000,std::size_t measure=4000){
 Result r;std::vector<float> l(total),rr(total);
 for(std::size_t i=0;i<total;++i){const float v=float(amp*std::sin(2*kPi*hz*double(i)/fs));l[i]=v;rr[i]=float(rightSign)*v;}
 for(std::size_t at=0;at<total&&r.ok;at+=256){const auto n=std::min<std::size_t>(256,total-at);r.ok=e.process(l.data()+at,rr.data()+at,n);}
 double a=0,b=0;for(std::size_t i=total-measure;i<total;++i){a+=double(l[i])*l[i];b+=double(rr[i])*rr[i];}
 r.left=std::sqrt(a/measure);r.right=std::sqrt(b/measure);r.l=l;return r;
}
double db(double x){return 20*std::log10(std::max(x,1e-12));}
plugin::PluginConfig cutConfig(double hz,double slope,bool brickwall,std::size_t taps){
 plugin::PluginConfig c;dsp::BandConfig b;b.type=dsp::FilterType::HighCut;b.frequency=hz;b.cutSlope=slope;b.brickwall=brickwall;c.bands[0]=b;c.advanced.linearPhaseTaps=taps;return c;
}
dsp::LimiterConfig maximumLimiter(){dsp::LimiterConfig m;m.enabled=true;m.mode=dsp::LimiterMode::TruePeak;m.lookaheadMs=dsp::limiter_parameters::lookaheadMax;return m;}
}
int main(){
 using namespace mpc;
 // A per-band tilt slope survives the plugin state codec and restores to the same host slot.
 {
  plugin::PluginConfig c;c.bands[5]=dsp::BandConfig{};c.bands[5]->type=dsp::FilterType::FlatTilt;
  ExtraHostValues extras{};for(auto& e:extras)e=factoryExtras();
  auto values=factoryExtras2All();values[5][FlatTiltSlope]=slotNorm(FlatTiltSlope,3.0f);
  CHECK(applyExtraHost2(c,extras,values)&&c.bands[5]->tiltSlope==3.0);
  const auto saved=plugin::encodePluginState(fs,c);CHECK(saved);
  const auto restored=plugin::decodePluginState(fs,*saved);CHECK(restored&&restored->bands[5]->tiltSlope==3.0);
  auto host=factoryExtras2All();encodeExtras2(*restored,host);CHECK(host==values);
  dsp::ParametricEQ::PreparedBand plan;CHECK(dsp::ParametricEQ::prepareBand(fs,*restored->bands[5],plan));
  CHECK(std::abs(db(std::abs(dsp::ParametricEQ::preparedResponse(plan,c.bands[5]->frequency*2.0)))-3.0)<0.2);
 }
 // ---- structural request <-> advanced config
 {
  AdvValues v=advDefaults();
  CHECK(structuralFrom(v)==Structural{});
  v[PhaseMode]=advNorm(PhaseMode,2);v[PhaseQuality]=advNorm(PhaseQuality,3);v[SpectralEnabled]=1;v[SpectralFft]=advNorm(SpectralFft,1);v[OutCharacter]=advNorm(OutCharacter,2);v[OutOversampling]=advNorm(OutOversampling,2);
  const auto s=structuralFrom(v);
  CHECK(s.linearTaps==2047&&s.naturalTaps==0&&s.spectralFft==1024&&s.character==dsp::CharacterMode::Warm&&s.oversampling==4);
  plugin::AdvancedConfig a;CHECK(!(structuralOf(a)==s));applyStructural(a,s);CHECK(structuralOf(a)==s);
  v[PhaseMode]=advNorm(PhaseMode,1);CHECK(structuralFrom(v).naturalTaps==2047&&structuralFrom(v).linearTaps==0);
 }
 // ---- reported latency: the budget equals the engine latency with the maximum limiter, and oversampling shows in it only with a non-clean character
 {
  struct Case {std::size_t linear,spectral;dsp::CharacterMode character;unsigned oversampling;};
  const Case cases[]={{0,0,dsp::CharacterMode::Clean,1},{255,0,dsp::CharacterMode::Clean,1},{2047,0,dsp::CharacterMode::Clean,1},{0,512,dsp::CharacterMode::Clean,1},
                      {0,0,dsp::CharacterMode::Subtle,1},{0,0,dsp::CharacterMode::Subtle,2},{0,0,dsp::CharacterMode::Warm,4},{255,1024,dsp::CharacterMode::Warm,2}};
  for(const auto& k:cases){
   plugin::PluginConfig c;c.advanced.linearPhaseTaps=k.linear;c.advanced.spectralFFT=k.spectral;c.advanced.character=k.character;c.advanced.oversampling=k.oversampling;c.limiter=maximumLimiter();
   const auto engine=plugin::prepareEngine(fs,c);CHECK(engine);
   CHECK(engine->latency()==latencyBudget(fs,c.advanced));
   plugin::PluginConfig d=c;d.limiter={};plugin::PresetManager manager(fs,d,latencyBudget(fs,d.advanced));CHECK(manager.latency()==latencyBudget(fs,c.advanced));
  }
  plugin::AdvancedConfig off,on;off.character=on.character=dsp::CharacterMode::Subtle;off.oversampling=1;on.oversampling=2;
  CHECK(advancedLatency(off)==0&&advancedLatency(on)==32&&latencyBreakdown(on,limiterLatencyBudget(fs)+32).character==32&&latencyBreakdown(on,limiterLatencyBudget(fs)+32).other==limiterLatencyBudget(fs));
  plugin::AdvancedConfig lin;lin.linearPhaseTaps=1023;lin.spectralFFT=2048;const auto info=latencyBreakdown(lin,5000);CHECK(info.phase==511&&info.spectral==2048&&info.other==5000-511-2048);
 }
 // ---- brickwall and fine slopes are steeper than the 96 dB/oct Butterworth (needs the stopped linear-phase design)
 {
  auto steep=plugin::prepareEngine(fs,cutConfig(2000,96,false,0));auto brick=plugin::prepareEngine(fs,cutConfig(2000,0,true,2047));auto fine=plugin::prepareEngine(fs,cutConfig(2000,45,false,2047));
  CHECK(steep&&brick&&fine);
  const auto a=run(*steep,2300,.5,1),b=run(*brick,2300,.5,1);
  const auto inBand=run(*brick,1000,.5,1);
  CHECK(a.ok&&b.ok&&inBand.ok);
  CHECK(db(b.left/(.5/std::sqrt(2.)))<db(a.left/(.5/std::sqrt(2.)))-10);   // brickwall: at least 10 dB below the 96 dB/oct Butterworth 15 % above the corner
  CHECK(db(inBand.left/(.5/std::sqrt(2.)))>-1);                            // pass band intact
  auto shallow=plugin::prepareEngine(fs,cutConfig(2000,12,false,2047));CHECK(shallow);
  const auto s12=run(*shallow,3000,.5,1),s45=run(*fine,3000,.5,1);CHECK(s12.ok&&s45.ok&&s45.left<s12.left);   // a 45 dB/oct fractional slope attenuates more than 12 dB/oct
  // without the stopped linear design the engine refuses both
  CHECK(!plugin::prepareEngine(fs,cutConfig(2000,0,true,0)));CHECK(!plugin::prepareEngine(fs,cutConfig(2000,45,false,0)));
 }
 // ---- applyExtraHost2: slope grid, brickwall, sidechain filters, round trip
 {
  plugin::PluginConfig c=cutConfig(2000,0,false,255);c.dynamics[0]=dsp::DynamicConfig{};
  ExtraHostValues extras{};for(auto& e:extras)e=factoryExtras();Extra2Values e2=factoryExtras2All();
  e2[0][CutMode]=1;
  CHECK(applyExtraHost2(c,extras,e2)&&c.bands[0]->brickwall);
  encodeExtras2(c,e2);CHECK(e2[0][CutMode]==1.f);
  c.advanced.linearPhaseTaps=0;CHECK(applyExtraHost2(c,extras,e2)&&!c.bands[0]->brickwall);   // without the linear design the request falls back
  CHECK(slopeRequestPending(c,e2));
  e2[0][CutMode]=0;e2[0][CutSlopeFine]=slotNorm(CutSlopeFine,2);   // 9 dB/oct
  CHECK(slopeRequestPending(c,e2)&&applyExtraHost2(c,extras,e2)&&c.bands[0]->cutSlope==12);
  c.advanced.linearPhaseTaps=255;CHECK(!slopeRequestPending(c,e2)&&applyExtraHost2(c,extras,e2)&&c.bands[0]->cutSlope==9);
  Extra2Values back=factoryExtras2All();encodeExtras2(c,back);CHECK(back[0][CutSlopeFine]==e2[0][CutSlopeFine]);
  // Selecting Q must clear a previous fine slope in both the engine and host snapshot.
  e2[0][CutSlopeFine]=0;
  CHECK(applyExtraHost2(c,extras,e2)&&c.bands[0]->cutSlope==0&&!c.bands[0]->brickwall);
  encodeExtras2(c,back);CHECK(back[0][CutSlopeFine]==0&&!slopeRequestPending(c,back));
  e2[0][ScHpf]=slotNorm(ScHpf,500);e2[0][ScLpf]=slotNorm(ScLpf,8000);
  CHECK(applyExtraHost2(c,extras,e2)&&std::abs(c.dynamics[0]->highPassHz-500)<1&&std::abs(c.dynamics[0]->lowPassHz-8000)<8);
  e2[0][ScHpf]=slotNorm(ScHpf,1500);e2[0][ScLpf]=slotNorm(ScLpf,1200);
  CHECK(applyExtraHost2(c,extras,e2)&&c.dynamics[0]->highPassHz>1000&&c.dynamics[0]->lowPassHz==0);   // an inverted pair switches the LPF off
  e2[0][ScHpf]=0;e2[0][ScLpf]=1;
  CHECK(applyExtraHost2(c,extras,e2)&&c.dynamics[0]->highPassHz==0&&c.dynamics[0]->lowPassHz==0);
 }
 // ---- listen: the detector signal (sidechain HPF / LPF) replaces the monitor path
 {
  plugin::PluginConfig c;dsp::BandConfig b;b.frequency=1000;c.bands[0]=b;
  dsp::DynamicConfig d;d.frequency=1000;d.enabled=true;d.highPassHz=2000;d.trigger=dsp::TriggerMode::Free;c.dynamics[0]=d;
  auto plain=plugin::prepareEngine(fs,c),heard=plugin::prepareEngine(fs,c);CHECK(plain&&heard);
  CHECK(heard->enqueueSidechainListen(0));
  const auto lowPlain=run(*plain,200,.5,1),lowHeard=run(*heard,200,.5,1);
  CHECK(lowPlain.ok&&lowHeard.ok&&lowHeard.left<lowPlain.left*.05);   // 200 Hz sits far below the 2 kHz detector HPF
  auto heard2=plugin::prepareEngine(fs,c);CHECK(heard2&&heard2->enqueueSidechainListen(0));
  const auto highHeard=run(*heard2,8000,.5,1);CHECK(highHeard.ok&&highHeard.left>.5/std::sqrt(2.)*.8);   // 8 kHz passes the detector filter
 }
 // ---- monitor: L / R / M / S replace both channels
 {
  struct Case {dsp::OutputMonitor mode;double rightSign;double expectLeft,expectRight;};
  const double rmsOne=.5/std::sqrt(2.);
  const Case cases[]={{dsp::OutputMonitor::Mid,-1,0,0},{dsp::OutputMonitor::Side,-1,rmsOne,rmsOne},{dsp::OutputMonitor::Left,0,rmsOne,rmsOne},{dsp::OutputMonitor::Right,0,0,0},{dsp::OutputMonitor::Off,0,rmsOne,0}};
  for(const auto& k:cases){
   plugin::PluginConfig c;c.output.monitor=k.mode;auto e=plugin::prepareEngine(fs,c);CHECK(e);
   const auto r=run(*e,1000,.5,k.rightSign,6000,2000);
   CHECK(r.ok&&std::abs(r.left-k.expectLeft)<.01&&std::abs(r.right-k.expectRight)<.01);
  }
 }
 // ---- spectral dynamics changes the audio; gain scale; dither; auto gain
 {
  plugin::PluginConfig off;plugin::PluginConfig on;on.advanced.spectralFFT=1024;on.advanced.spectral.thresholdDb=-40;on.advanced.spectral.rangeDb=-20;on.advanced.spectral.ratio=4;
  auto a=plugin::prepareEngine(fs,off),b=plugin::prepareEngine(fs,on);CHECK(a&&b);
  const auto plain=run(*a,1000,.5,1,24000,4000),spectral=run(*b,1000,.5,1,24000,4000);
  CHECK(plain.ok&&spectral.ok&&spectral.left<plain.left*.8);
  plugin::PluginConfig bell;dsp::BandConfig bb;bb.frequency=1000;bb.gain=12;bell.bands[0]=bb;
  auto full=plugin::prepareEngine(fs,bell);bell.staticGainScale=50;auto half=plugin::prepareEngine(fs,bell);CHECK(full&&half);
  const auto f=run(*full,1000,.1,1),h=run(*half,1000,.1,1);CHECK(std::abs((db(f.left)-db(h.left))-6)<.6);   // 12 dB bell at 50 % scale = 6 dB
  plugin::PluginConfig dither;dither.ditherBits=16;auto q=plugin::prepareEngine(fs,dither);CHECK(q);
  const auto d=run(*q,1000,.3,1,4000,2000);CHECK(d.ok);
  for(std::size_t i=2000;i<4000;++i){const double scaled=double(d.l[i])*32768.;CHECK(std::abs(scaled-std::round(scaled))<1e-3);}
  auto n=plugin::prepareEngine(fs,plugin::PluginConfig{});const auto clean=run(*n,1000,.3,1,4000,2000);
  bool any=false;for(std::size_t i=2000;i<4000;++i){const double scaled=double(clean.l[i])*32768.;if(std::abs(scaled-std::round(scaled))>1e-3)any=true;}CHECK(any);
 }
 {
  plugin::PluginConfig c;dsp::BandConfig bb;bb.frequency=1000;bb.gain=6;c.bands[0]=bb;
  AdvValues v=advDefaults();
  CHECK(applyAutoGain(c,v,fs,0)&&c.output.autoGainDb==0);                      // switch off
  v[OutAutoGain]=1;CHECK(applyAutoGain(c,v,fs,0)&&c.output.autoGainDb<-.2&&c.output.autoGainDb>-6);   // estimated: the boost is given back
  v[OutAutoGainMode]=1;CHECK(applyAutoGain(c,v,fs,-3.5)&&c.output.autoGainDb==-3.5);   // measured value
  CHECK(applyAutoGain(c,v,fs,40)&&c.output.autoGainDb==dsp::autogain_parameters::compensationMax);
 }
 // ---- measured auto gain: pre -6 dB louder than post -> +6 dB; the pre signal is aligned by the reported latency
 {
  AutoGainMeasure m(fs);m.start();plugin::AnalyzerPacket p;p.latencyKnown=true;p.latencySamples=64;
  for(std::size_t packet=0;packet<2500;++packet){
   for(std::size_t i=0;i<plugin::AnalyzerPacket::frames;++i){
    const double t=double(packet*plugin::AnalyzerPacket::frames+i);
    p.preL[i]=p.preR[i]=float(.5*std::sin(2*kPi*440*t/fs));
    p.postL[i]=p.postR[i]=float(.25*std::sin(2*kPi*440*(t-64)/fs));
   }
   m.consume(p);
  }
  const auto c=m.compensationDb();CHECK(c&&std::abs(*c-6.02)<.3);
 }
 // ---- hand-over to the audio thread only while stopped
 {
  int a=1,b=2;StoppedSwap<int> swap;swap.install(&a);
  CHECK(swap.acquire(true)==&a&&swap.offer(&b)&&!swap.offer(&a)&&swap.pending());
  CHECK(swap.acquire(false)==&a&&swap.pending()&&swap.takeRetired()==nullptr);   // playing: nothing is taken
  CHECK(swap.acquire(true)==&b&&!swap.pending()&&swap.takeRetired()==&a&&swap.takeRetired()==nullptr&&swap.active()==&b);
  CHECK(swap.offer(&a)&&swap.withdraw()==&a&&swap.withdraw()==nullptr&&swap.acquire(true)==&b);
 }
 // Race acquisition against withdrawal without freeing either sentinel.
 {
  int a=1,b=2;
  StoppedSwap<int> swap;
  constexpr int rounds=10000;
  std::atomic<int> start{0},done{0};
  int* seen=nullptr;
  std::thread audio([&]{
   for(int i=1;i<=rounds;++i){
    while(start.load()!=i)std::this_thread::yield();
    seen=swap.acquire(true);
    done.store(i);
   }
  });
  bool exclusive=true;
  for(int i=1;i<=rounds;++i){
   swap.install(&a);
   swap.offer(&b);
   start.store(i);
   if(i%2)std::this_thread::yield();
   auto* withdrawn=swap.withdraw();
   while(done.load()!=i)std::this_thread::yield();
   auto* retired=swap.takeRetired();
   exclusive&=withdrawn==&b ? seen==&a&&!retired : !withdrawn&&seen==&b&&retired==&a;
  }
  audio.join();
  CHECK(exclusive);
 }
 // ---- Link L+R
 {
  BandHostValues before;for(std::size_t i=0;i<before.size();++i)before[i]=hostFactory(i).band;
  const auto pack=[&](dsp::Placement p,double hz,double gain){dsp::BandConfig b;b.placement=p;b.frequency=hz;b.gain=gain;BandBinding::NormalizedBand n{};for(std::size_t i=0;i<n.size();++i)n[i]=float(BandBinding::read(b,plugin::bandFields[i].field,48000).value_or(0.));return n;};
  before[0]=pack(dsp::Placement::Left,1000,3);before[1]=pack(dsp::Placement::Right,1000,3);before[2]=pack(dsp::Placement::Right,1000,3);
  auto after=before;
  std::size_t gainField=0;for(std::size_t i=0;i<plugin::bandFieldCount;++i)if(plugin::bandFields[i].field==plugin::BandParameter::Gain)gainField=i;
  after[0][gainField]=before[0][gainField]+.1f;
  auto linked=after;CHECK(mirrorLinked(linked,before)&&linked[1][gainField]==after[0][gainField]&&linked[2]==before[2]);   // the first matching partner follows
  auto odd=before;odd[1]=pack(dsp::Placement::Right,2000,3);odd[2]=odd[1];auto edited=odd;edited[0][gainField]+=.1f;auto copy=edited;CHECK(!mirrorLinked(copy,odd)&&copy==edited);   // no partner with equal values
  auto two=after;two[1][gainField]+=.1f;auto keep=two;CHECK(!mirrorLinked(keep,before)&&keep==two);   // two edits at once are not mirrored
 }
 // ---- a linear-phase configuration and a spectral parameter edit still go live through the padded swap (rebuilt, warmed and crossfaded)
 {
  plugin::PluginConfig c=cutConfig(2000,12,false,255);c.advanced.spectralFFT=512;
  plugin::PresetManager manager(fs,c,latencyBudget(fs,c.advanced));
  std::vector<float> l(256),r(256);
  const auto settle=[&]{for(int i=0;i<400&&manager.fullRecallBusy();++i)CHECK(manager.process(l.data(),r.data(),256));return 0;};
  auto next=manager.state();next.bands[0]->frequency=3000;
  CHECK(manager.commitLivePadded(next));CHECK(settle()==0);CHECK(!manager.fullRecallBusy()&&manager.state().bands[0]->frequency==3000);
  next=manager.state();next.advanced.spectral.thresholdDb=-50;
  CHECK(manager.commitLivePadded(next));CHECK(settle()==0);CHECK(manager.state().advanced.spectral.thresholdDb==-50);
  next=manager.state();next.advanced.spectralFFT=8192;   // a latency far beyond the reserved budget is refused
  CHECK(!manager.commitLivePadded(next));
 }
 // Reset must leave the worker free to consume subsequent host edits.
 for(bool linear : {true,false}){
  plugin::PluginConfig c=cutConfig(2000,12,false,linear?255:0);
  if(!linear)c.advanced.naturalPhaseTaps=255;
  plugin::PresetManager manager(fs,c,latencyBudget(fs,c.advanced));
  CHECK(manager.resetPaddedAudioQuiescent());
  CHECK(manager.replayPaddedState());
  std::vector<float> l(256),r(256);
  for(int i=0;i<400&&manager.fullRecallBusy();++i)CHECK(manager.process(l.data(),r.data(),256));
  CHECK(!manager.fullRecallBusy());
  auto next=manager.state();
  next.bands[0]->frequency=3000;
  CHECK(manager.commitLivePadded(next));
 }
 return 0;
}

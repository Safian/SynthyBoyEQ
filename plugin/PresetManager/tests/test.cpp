#include <PresetManager/PresetManager.h>
#include <PresetManager/PresetStore.h>
#include <chrono>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy;plugin::PresetManager m(48000);CHECK(m.latency()==0);auto s=m.state();s.output.outputGainDb=6;CHECK(m.commit(s)&&m.saveAB(1));float l=.25f,r=-.25f;CHECK(m.process(&l,&r,1)&&std::abs(l-.25*std::pow(10.,.3))<1e-7&&r==-l);auto text=m.encode();CHECK(text);CHECK(m.undo()&&m.state().output.outputGainDb==0);CHECK(m.redo()&&m.state().output.outputGainDb==6);s.advanced.spectralFFT=128;s.advanced.spectral.rangeDb=0;CHECK(m.commit(s)&&m.latency()==128);auto bad=s;bad.ditherBits=12;CHECK(!m.commit(bad)&&m.latency()==128);CHECK(m.recallAB(1)&&m.latency()==0);CHECK(!m.recallAB(0));CHECK(m.decodeAndCommit(*text));CHECK(!m.decodeAndCommit(*text+"junk"));for(int i=0;i<80;++i){s=m.state();s.output.outputGainDb=i%10;CHECK(m.commit(s));}int count=0;while(m.undo())++count;CHECK(count==64);count=0;while(m.redo())++count;CHECK(count==64);
 plugin::PresetManager live(48000);auto desired=live.state();dsp::BandConfig band;band.gain=6;desired.bands[0]=band;desired.output.outputGainDb=6;CHECK(live.commitLiveStatic(desired.bands,desired.output));CHECK(live.state().bands[0]->gain==6&&live.saveAB(0));auto invalid=desired;invalid.bands[0]->frequency=48000;CHECK(!live.commitLiveStatic(invalid.bands,invalid.output));
 std::array<float,2048> left{},right{};for(std::size_t i=0;i<left.size();++i)left[i]=right[i]=.1f*std::cos(2*dsp::pi*1000*i/48000);live.configureAnalyzerStopped(true);CHECK(live.process(left.data(),right.data(),left.size()));plugin::EQTelemetry reading;CHECK(live.pollTelemetry(reading)&&reading.appliedTransactions==1);plugin::AnalyzerPacket packet;CHECK(live.pollAnalyzer(packet));
 desired.output.outputGainDb=3;CHECK(live.commitLiveStatic(desired.bands,desired.output));CHECK(live.resetStopped());CHECK(live.state().output.outputGainDb==3);CHECK(live.recallLiveStaticAB(0)&&live.state().output.outputGainDb==6);CHECK(live.resetStopped());
 auto phase=live.state();phase.advanced.naturalPhaseTaps=128;CHECK(live.commit(phase));CHECK(!live.commitLiveStatic(desired.bands,desired.output));
plugin::PresetManager history(48000);auto next=history.state();next.output.outputGainDb=3;CHECK(history.commitLiveStatic(next.bands,next.output));next.output.outputGainDb=6;CHECK(history.commitLiveStatic(next.bands,next.output));CHECK(history.undoLiveStatic()&&history.state().output.outputGainDb==3);CHECK(history.redoLiveStatic()&&history.state().output.outputGainDb==6);CHECK(!history.undoLiveStatic()&&history.state().output.outputGainDb==6); // queue full
for(int i=0;i<4;++i){left.fill(.1f);right.fill(.1f);CHECK(history.process(left.data(),right.data(),left.size()));}CHECK(history.pollTelemetry(reading)&&reading.appliedTransactions==4);CHECK(history.undoLiveStatic()&&history.state().output.outputGainDb==3);CHECK(history.resetStopped());next=history.state();next.advanced.spectral.autoTiming=true;CHECK(history.commit(next));CHECK(!history.undoLiveStatic()&&history.state().advanced.spectral.autoTiming);CHECK(history.undo()&&!history.state().advanced.spectral.autoTiming);CHECK(!history.redoLiveStatic());
// Managed live split, codec recall, audition and failure atomicity.
plugin::PresetManager split(48000);auto splitState=split.state();band={};band.gain=6;splitState.bands[0]=band;CHECK(split.commit(splitState));auto unsplit=split.encode();CHECK(unsplit);CHECK(split.splitLiveStatic(0,true));CHECK(split.state().bands[0]->placement==dsp::Placement::Mid&&split.state().bands[1]->placement==dsp::Placement::Side);CHECK(!split.splitLiveStatic(0,true));CHECK(split.undoLiveStatic()&&!split.state().bands[1]);CHECK(split.redoLiveStatic()&&split.state().bands[1]);CHECK(split.decodeAndCommitLiveStatic(*unsplit)&&!split.state().bands[1]);CHECK(!split.decodeAndCommitLiveStatic(*unsplit)); // full transaction queue
for(int i=0;i<4;++i){left.fill(.1f);right.fill(.1f);CHECK(split.process(left.data(),right.data(),left.size()));}CHECK(split.pollTelemetry(reading)&&reading.appliedTransactions==4&&reading.rejectedTransactions==0);
CHECK(split.auditionBand(0)&&split.clearAudition());CHECK(!split.auditionBand(23));CHECK(!split.decodeAndCommitLiveStatic(*unsplit+"junk"));auto changed=split.state();changed.advanced.spectralFFT=128;auto advancedPreset=plugin::encodePluginState(48000,changed);CHECK(advancedPreset&&!split.decodeAndCommitLiveStatic(*advancedPreset)&&split.latency()==0);
changed=split.state();dsp::DynamicConfig dynamic;dynamic.enabled=true;changed.dynamics[0]=dynamic;CHECK(split.commit(changed)&&!split.splitLiveStatic(0,false));
// Full compatible live preset includes dynamic enable/config/removal; advanced latency changes reject.
plugin::PresetManager dyn(48000);auto dstate=dyn.state();dynamic={};dynamic.enabled=true;dynamic.trigger=dsp::TriggerMode::Free;dynamic.attackMs=0;dynamic.releaseMs=0;dynamic.thresholdDb=-30;dynamic.ratio=10;dynamic.kneeDb=0;dynamic.rangeDb=-6;dstate.dynamics[0]=dynamic;CHECK(dyn.commitLive(dstate)&&dyn.saveAB(1));auto dynamicBytes=dyn.encode();CHECK(dynamicBytes);auto dBad=dstate;dBad.dynamics[0]->q=-1;CHECK(!dyn.commitLive(dBad)&&dyn.state().dynamics[0]->q==dynamic.q);CHECK(dyn.undoLive()&&!dyn.state().dynamics[0]);CHECK(dyn.redoLive()&&dyn.state().dynamics[0]);
for(int i=0;i<3;++i){for(std::size_t j=0;j<left.size();++j)left[j]=right[j]=static_cast<float>(std::cos(2*dsp::pi*1000*j/48000));CHECK(dyn.process(left.data(),right.data(),left.size()));}CHECK(dyn.pollTelemetry(reading)&&reading.appliedTransactions==3&&reading.dynamic[0].appliedGainDb<-5.9);
CHECK(dyn.commitLive(plugin::PluginConfig{}));CHECK(dyn.recallLiveAB(1)&&dyn.decodeAndCommitLive(*dynamicBytes));dBad=dyn.state();dBad.advanced.spectralFFT=128;CHECK(!dyn.commitLive(dBad)&&dyn.latency()==0);
// Persistent band ids: assigned on commit, kept through undo/redo, never reused for a later band.
{plugin::PresetManager ids(48000);auto c=ids.state();c.bands[2]=dsp::BandConfig{};CHECK(ids.commit(c));const auto first=ids.state().bands[2]->id;CHECK(first!=0);
 c=ids.state();c.bands[2].reset();c.bands[0]=dsp::BandConfig{};CHECK(ids.commit(c));const auto second=ids.state().bands[0]->id;CHECK(second!=0&&second!=first);
 CHECK(ids.undo()&&ids.state().bands[2]->id==first);
 const auto encoded=ids.encode();CHECK(encoded);
 plugin::PresetManager restored(48000);
 CHECK(restored.decodeAndCommit(*encoded)&&restored.state().bands[2]->id==first);
 auto added=restored.state();added.bands[5]=dsp::BandConfig{};
 CHECK(restored.commit(added)&&restored.state().bands[5]->id>second);
 CHECK(ids.redo()&&ids.state().bands[0]->id==second);
 CHECK(ids.undo()&&ids.state().bands[2]->id==first);
 c=ids.state();c.bands[2].reset();c.bands[5]=dsp::BandConfig{};CHECK(ids.commit(c));
 const auto third=ids.state().bands[5]->id;CHECK(third!=first&&third!=second);CHECK(ids.state().nextBandId>third);}
// A failed transaction must not consume the next id or poison future edits.
{
 plugin::PresetManager manager(48000);
 auto invalid=manager.state();invalid.nextBandId=UINT32_MAX;invalid.bands[0]=dsp::BandConfig{};
 CHECK(!manager.commit(invalid)&&!manager.commitLive(invalid));
 invalid.nextBandId=123;invalid.bands[0]->q=-1;
 CHECK(!manager.commit(invalid));
 auto valid=manager.state();valid.bands[1]=dsp::BandConfig{};
 CHECK(manager.commit(valid)&&manager.state().bands[1]->id==1);
}
{
 namespace fs=std::filesystem;
 const auto base=fs::temp_directory_path()/("sbeq-preset-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 CHECK(fs::create_directory(base));
 struct Cleanup {fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{base};
 auto factory=base/"factory",user=base/"user";
 CHECK(fs::create_directory(factory)&&fs::create_directory(user));
 plugin::PresetStore store(factory,user);
 plugin::PresetManager mgr(48000);
 const auto initial=mgr.encode();CHECK(initial);
 std::ofstream(factory/"default.sbeq",std::ios::binary)<<*initial;
 CHECK(!plugin::PresetStore(factory,factory).saveUser(mgr,0));
 fs::create_directory_symlink(factory,base/"alias");
 CHECK(!plugin::PresetStore(factory,base/"alias").saveUser(mgr,0));
 auto preset=mgr.state();preset.output.outputGainDb=3;
 CHECK(mgr.commit(preset)&&store.saveUser(mgr,0));
 preset.output.outputGainDb=6;
 CHECK(mgr.commit(preset)&&store.saveUser(mgr,1));
 CHECK(store.recallFactoryStopped(mgr,0)&&mgr.state().output.outputGainDb==0);
 CHECK(fs::create_directory(user/"1.sbeq.writing")&&!store.saveUser(mgr,1));
 CHECK(fs::remove(user/"1.sbeq.writing"));
 CHECK(store.recallUserStopped(mgr,1)&&mgr.state().output.outputGainDb==6);
 CHECK(store.recallUserStopped(mgr,0)&&mgr.state().output.outputGainDb==3);
 std::ofstream(user/"2.sbeq",std::ios::binary)<<*initial<<std::string(plugin::pluginStateByteLimit,' ');
 CHECK(!store.recallUserStopped(mgr,2)&&!store.recallUserStopped(mgr,3));
 fs::create_symlink(factory/"default.sbeq",user/"4.sbeq");
 CHECK(!store.recallUserStopped(mgr,4));
 CHECK(fs::create_directory(user/"5.sbeq"));
 CHECK(!store.saveUser(mgr,5)&&fs::is_directory(user/"5.sbeq")&&!fs::exists(user/"5.sbeq.writing"));
 CHECK(mgr.state().output.outputGainDb==3&&mgr.undo()&&mgr.state().output.outputGainDb==6);
 CHECK(mgr.redo()&&mgr.state().output.outputGainDb==3);
 CHECK(store.saveUser(mgr,4)&&!fs::is_symlink(user/"4.sbeq"));
 CHECK(store.recallFactoryStopped(mgr,0)&&mgr.state().output.outputGainDb==0);
 CHECK(store.recallUserStopped(mgr,4)&&mgr.state().output.outputGainDb==3);
 CHECK(store.saveUser(mgr,1)&&store.recallUserStopped(mgr,1)&&mgr.state().output.outputGainDb==3);
}
{
 plugin::PresetManager mgr(48000,{},plugin::HostNegotiatedLatency{});
 auto target=mgr.state();target.advanced.spectralFFT=128;
 auto request=mgr.requestHostRecall(target);CHECK(request);
 left.fill(.1f);right.fill(.1f);
 CHECK(mgr.process(left.data(),right.data(),left.size())&&mgr.hostRecallReady(request->token));
 CHECK(!mgr.processHostBoundary(left.data(),right.data(),128,request->token,127));
 CHECK(mgr.processHostBoundary(left.data(),right.data(),128,request->token,128));
 target.output.outputGainDb=3;
 CHECK(!mgr.commitLive(target)&&mgr.state().advanced.spectralFFT==0);
 auto result=mgr.pollHostRecall();CHECK(result&&result->applied&&result->token==request->token);
 CHECK(mgr.commitLive(target)&&mgr.process(left.data(),right.data(),left.size()));
 CHECK(!mgr.fullRecallBusy()&&!mgr.pollHostRecall()&&mgr.state().output.outputGainDb==3);
}
// Multiple accepted moves in one graph gesture share a history entry.
{
 plugin::PresetManager grouped(48000,{},128);
 std::array<float,256> left{},right{};
 const auto drain=[&]{
  for(int i=0;i<5;++i){
   left.fill(.125f);right.fill(.125f);
   if(!grouped.process(left.data(),right.data(),left.size()))return false;
  }
  return std::abs(left.back()-.125*std::pow(10.,grouped.state().output.outputGainDb/20))<1e-6;
 };
 auto edit=grouped.state();
 edit.output.outputGainDb=3;
 CHECK(grouped.commitLivePadded(edit,1)&&drain());
 edit.output.outputGainDb=6;
 CHECK(grouped.commitLivePadded(edit,1)&&drain());
 auto invalid=edit;invalid.ditherBits=12;
 CHECK(!grouped.commitLivePadded(invalid,1)&&grouped.state().output.outputGainDb==6);
 CHECK(grouped.undoLivePadded()&&grouped.state().output.outputGainDb==0&&drain());
 CHECK(!grouped.undoLivePadded());
 CHECK(grouped.redoLivePadded()&&grouped.state().output.outputGainDb==6&&drain());
 edit.output.outputGainDb=9;
 CHECK(grouped.commitLivePadded(edit,2)&&drain());
 edit.output.outputGainDb=12;
 CHECK(grouped.commitLivePadded(edit)&&drain());
 edit.output.outputGainDb=15;
 CHECK(grouped.commitLivePadded(edit,2)&&drain());
 CHECK(grouped.undoLivePadded()&&grouped.state().output.outputGainDb==12&&drain());
 CHECK(grouped.undoLivePadded()&&grouped.state().output.outputGainDb==9&&drain());
 CHECK(grouped.undoLivePadded()&&grouped.state().output.outputGainDb==6&&drain());
}
{
 // sameNonLiveState() fast field-by-field comparison
 plugin::PluginConfig a,b;
 CHECK(plugin::sameNonLiveState(a,b,true));
 CHECK(plugin::sameNonLiveState(a,b,false));
 b=a;b.limiter.enabled=!a.limiter.enabled;CHECK(!plugin::sameNonLiveState(a,b,false));
 b=a;b.advanced.linearPhaseTaps=129;CHECK(!plugin::sameNonLiveState(a,b,false));
 b=a;b.advanced.spectral.thresholdDb=-18.0;CHECK(!plugin::sameNonLiveState(a,b,false));
 b=a;b.ditherBits=24;CHECK(!plugin::sameNonLiveState(a,b,false));
 b=a;b.staticGainScale=1.5;CHECK(!plugin::sameNonLiveState(a,b,false));
 b=a;b.dynamics[0]=dsp::DynamicConfig{};
 CHECK(plugin::sameNonLiveState(a,b,false));
 CHECK(!plugin::sameNonLiveState(a,b,true));
 a.dynamics[0]=dsp::DynamicConfig{};
 CHECK(plugin::sameNonLiveState(a,b,true));
 b.dynamics[0]->thresholdDb=-20.0;
 CHECK(!plugin::sameNonLiveState(a,b,true));
}
{
 // FIR-only live swap: Linear Phase (129 taps) + SpectralDynamics (128 FFT)
 plugin::PluginConfig init;
 init.advanced.linearPhaseTaps=129;
 init.advanced.spectralFFT=128;
 init.advanced.spectral.rangeDb=0;
 dsp::BandConfig band;
 band.type=dsp::FilterType::Bell;
 band.frequency=1000.0;
 band.q=1.0;
 band.gain=0.0;
 band.enabled=true;
 init.bands[0]=band;
 plugin::PresetManager firPm(48000,init,std::optional<std::size_t>{64+128});
 const auto expectedLatency=firPm.latency();
 CHECK(expectedLatency==64+128);

 auto edit=firPm.state();
 edit.bands[0]->gain=6.0;
 CHECK(firPm.commitLivePadded(edit));
 CHECK(firPm.latency()==expectedLatency);

 // Process blocks to warm and crossfade to the new +6 dB band gain at 1 kHz.
 std::vector<float> l(256,0.0f),r(256,0.0f);
 double phase=0.0;
 const double inc=2.0*3.14159265358979323846*1000.0/48000.0;
 float peakAfter=0.0f;
 for(int blk=0;blk<8;++blk){
  for(std::size_t i=0;i<l.size();++i){
   const float s=static_cast<float>(0.25*std::sin(phase));
   l[i]=s;r[i]=s;
   phase+=inc;
  }
  CHECK(firPm.process(l.data(),r.data(),l.size()));
  if(blk>=6){
   for(float v:l)peakAfter=std::max(peakAfter,std::abs(v));
  }
 }
 // +6 dB at 1 kHz means ~0.5 peak from 0.25 input
 CHECK(peakAfter>0.42f);
}
// Phase modes accept every routing, and an invalid edit is told apart from a busy queue.
for(bool linear:{true,false}){
 plugin::PluginConfig start;start.bands[0]=dsp::BandConfig{};(linear?start.advanced.linearPhaseTaps:start.advanced.naturalPhaseTaps)=linear?511:255;
 plugin::PresetManager phase(48000,start,std::size_t{4096});
 std::array<float,128> x{},y{};
 const auto commit=[&](const plugin::PluginConfig& c){for(int i=0;i<200;++i){if(phase.commitLivePadded(c))return true;phase.process(x.data(),y.data(),x.size());}return false;};
 for(auto placement:{dsp::Placement::Left,dsp::Placement::Right,dsp::Placement::Mid,dsp::Placement::Side}){auto c=phase.state();c.bands[0]->placement=placement;c.bands[0]->gain+=1;CHECK(commit(c));}
 auto c=phase.state();c.bands[1]=dsp::BandConfig{};c.bands[1]->type=dsp::FilterType::AllPass;CHECK(commit(c));
 CHECK(!phase.acceptsPaddedEdit());
 for(int i=0;i<200&&!phase.acceptsPaddedEdit();++i)phase.process(x.data(),y.data(),x.size());
 CHECK(phase.acceptsPaddedEdit());
 auto invalid=phase.state();invalid.bands[0]->q=-1;CHECK(!phase.commitLivePadded(invalid)&&phase.acceptsPaddedEdit());
 c=phase.state();c.output.outputGainDb=-6;CHECK(phase.commitLivePadded(c));
}
// Limiter controls join the running engine: the next edit is accepted at once and no replacement engine is faded in (the swap counts those as applied transactions). A topology change still warms a new engine.
{
 plugin::PluginConfig start;start.limiter.enabled=true;start.limiter.lookaheadMs=5;start.limiter.thresholdDb=-6;start.limiter.ceilingDb=-3;start.limiter.releaseMs=500;
 plugin::PresetManager limited(48000,start,std::size_t{960});
 std::array<float,128> x{},y{};double phase=0,last=0,step=0;plugin::EQTelemetry t;
 const auto run=[&](int blocks,double level){for(int b=0;b<blocks;++b){for(std::size_t i=0;i<x.size();++i){x[i]=y[i]=static_cast<float>(level*std::sin(phase));phase+=2*3.14159265358979323846*200/48000;}if(!limited.process(x.data(),y.data(),x.size()))return false;while(limited.pollTelemetry(t)){}for(float v:x){step=std::max(step,std::abs(v-last));last=v;}}return true;};
 CHECK(run(100,1.)&&limited.acceptsPaddedEdit());step=0;CHECK(run(20,1.));const double steady=step;step=0;
 for(double threshold:{-7.,-8.,-9.}){auto c=limited.state();c.limiter.thresholdDb=threshold;c.limiter.releaseMs=400;CHECK(limited.commitLivePadded(c)&&limited.acceptsPaddedEdit());CHECK(run(4,1.));}
 CHECK(run(100,1.)&&step<1.1*steady);
 CHECK(t.appliedTransactions==0&&t.rejectedTransactions==0&&std::abs(t.limiter.leftReductionDb+9)<.1);
 auto c=limited.state();c.limiter.lookaheadMs=2;CHECK(limited.commitLivePadded(c)&&!limited.acceptsPaddedEdit());
}
// A limiter that needs more delay than the budget stays off in the running engine: the rest of the edit goes live, the request is kept,
// and the undo history and A/B store move to the rebuilt manager.
{
 plugin::PresetManager held(48000,{},std::size_t{0});
 std::array<float,128> x{},y{};
 const auto level=[&](plugin::PresetManager& m){for(int i=0;i<400&&(i<20||!m.acceptsPaddedEdit());++i){x.fill(.1f);y.fill(.1f);if(!m.process(x.data(),y.data(),x.size()))return -1.f;}return x.back();};
 auto c=held.state();c.limiter.enabled=true;c.limiter.mode=dsp::LimiterMode::TruePeak;c.output.outputGainDb=6;
 CHECK(held.commitLivePadded(c)&&held.latency()==0&&held.latencyPending()&&held.state().limiter.enabled);
 CHECK(std::abs(level(held)-.1*std::pow(10.,.3))<1e-4&&held.saveAB(0));
 CHECK(held.undoLivePadded()&&!held.latencyPending()&&!held.state().limiter.enabled&&std::abs(level(held)-.1)<1e-4);
 CHECK(held.redoLivePadded()&&held.latencyPending()&&held.latency()==0&&level(held)>0);
 c=held.state();c.limiter.enabled=false;c.output.outputGainDb=0;CHECK(held.commitLivePadded(c)&&!held.latencyPending()&&level(held)>0);
 CHECK(held.recallLivePaddedAB(0)&&held.latencyPending()&&held.latency()==0&&level(held)>0);
 CHECK(held.resetPaddedAudioQuiescent()&&held.replayPaddedState()&&held.latency()==0&&level(held)>0);
 const auto budget=*dsp::LookaheadLimiter::latencyFor(48000,held.state().limiter);
 plugin::PresetManager rebuilt(48000,held.snapshot(),budget);
 held.handOver(rebuilt);
 CHECK(rebuilt.latency()==budget&&!rebuilt.latencyPending()&&rebuilt.hasAB(0)&&rebuilt.snapshot().nextBandId==held.snapshot().nextBandId);
 CHECK(rebuilt.undoLivePadded()&&!rebuilt.state().limiter.enabled&&rebuilt.latencyPending()&&rebuilt.latency()==budget&&level(rebuilt)>0);
 CHECK(rebuilt.redoLivePadded()&&rebuilt.state().limiter.enabled&&!rebuilt.latencyPending());
}
// An entry the replacement cannot realise is dropped, so Undo reaches the ones behind it.
{
 plugin::PresetManager old(48000,{},std::size_t{0});std::array<float,128> x{},y{};
 const auto settle=[&](plugin::PresetManager& m){for(int i=0;i<400&&(i<20||!m.acceptsPaddedEdit());++i)if(!m.process(x.data(),y.data(),x.size()))return false;return m.acceptsPaddedEdit();};
 for(int gain=1;gain<=3;++gain){auto c=old.state();c.output.outputGainDb=gain;CHECK(old.commitLivePadded(c)&&settle(old));}
 auto wrong=old.state();wrong.output.outputGainDb=2;wrong.ditherBits=12;old.insertStep(wrong,0);
 plugin::PresetManager rebuilt(48000,old.snapshot(),std::size_t{0});
 old.handOver(rebuilt);
 CHECK(rebuilt.undoLivePadded()&&rebuilt.state().output.outputGainDb==2&&rebuilt.state().ditherBits==0);
}
// Automation moves the state without a step: Undo and Redo keep the edits of the user, and the first value of a drag can join its step.
{
 plugin::PresetManager m(48000,{},std::size_t{0});std::array<float,128> x{},y{};
 const auto set=[&](double gain,std::uint64_t group,bool step){auto c=m.state();c.output.outputGainDb=gain;const bool ok=m.commitLivePadded(c,group,step);for(int i=0;i<20;++i)m.process(x.data(),y.data(),x.size());return ok;};
 const auto gain=[&]{return m.state().output.outputGainDb;};
 const auto settle=[&]{for(int i=0;i<20;++i)m.process(x.data(),y.data(),x.size());return true;};
 CHECK(set(1,0,true)&&set(2,0,true));
 for(int i=0;i<100;++i)CHECK(set(3+.01*i,0,false));
 CHECK(m.undoLivePadded()&&gain()==1&&settle());
 for(int i=0;i<100;++i)CHECK(set(5+.01*i,0,false));
 CHECK(m.redoLivePadded()&&std::abs(gain()-3.99)<1e-9&&settle()&&m.undoLivePadded()&&settle()&&m.undoLivePadded()&&gain()==0&&settle());
 const auto before=m.state();
 CHECK(set(4,0,false)&&!m.undoLivePadded());
 m.insertStep(before,7);CHECK(set(5,7,true)&&m.undoLivePadded()&&gain()==0);
}
// Another phase mode is a request until a rebuild: the engine keeps its filters and its delay, and A/B and Undo bring each mode back.
{
 plugin::PluginConfig c;dsp::BandConfig cut;cut.type=dsp::FilterType::LowCut;cut.frequency=400;cut.cutSlope=12;c.bands[0]=cut;
 plugin::PresetManager m(48000,c,std::size_t{0});std::array<float,128> x{},y{};
 const auto settle=[&](plugin::PresetManager& p){for(int i=0;i<400&&(i<20||!p.acceptsPaddedEdit());++i)if(!p.process(x.data(),y.data(),x.size()))return false;return p.acceptsPaddedEdit();};
 CHECK(m.saveAB(0));
 auto next=m.state();next.advanced.linearPhaseTaps=255;next.bands[0]->cutSlope=9;next.bands[0]->brickwall=true;
 CHECK(m.commitLivePadded(next)&&settle(m)&&m.latency()==0&&m.state().bands[0]->brickwall&&m.state().advanced.linearPhaseTaps==255);
 CHECK(m.running().advanced.linearPhaseTaps==0&&!m.running().bands[0]->brickwall&&m.running().bands[0]->cutSlope==12&&m.saveAB(1));
 plugin::PresetManager linear(48000,m.snapshot(),std::size_t{127});m.handOver(linear);
 CHECK(plugin::structuralOf(linear.running().advanced)==plugin::structuralOf(linear.state().advanced));
 CHECK(linear.recallLivePaddedAB(0)&&settle(linear)&&linear.state().advanced.linearPhaseTaps==0&&linear.running().advanced.linearPhaseTaps==255&&linear.latency()==127);
 CHECK(linear.recallLivePaddedAB(1)&&settle(linear)&&linear.state().bands[0]->brickwall&&linear.state().bands[0]->cutSlope==9&&linear.running().bands[0]->brickwall);
 CHECK(linear.undoLivePadded()&&settle(linear)&&linear.undoLivePadded()&&settle(linear)&&linear.undoLivePadded()&&settle(linear)&&linear.state().advanced.linearPhaseTaps==0);
}
return EXIT_SUCCESS;}

#pragma once
#include <functional>
#include <PluginState/PluginState.h>
#include <PresetsAutomation/PresetsAutomation.h>
#include <stdexcept>

namespace synthyboy::plugin {
// Owns the configuration, its history and the one engine that runs it. A live change is a transaction of that engine; only a stopped
// edit builds another one. All control operations have one producer; the audio callback never owns history.
// The settings that only a rebuilt engine can apply, because they change its latency.
struct Structural {
 std::size_t linearTaps=0,naturalTaps=0,spectralFft=0;dsp::CharacterMode character=dsp::CharacterMode::Clean;unsigned oversampling=1;
 bool operator==(const Structural& o)const noexcept{return linearTaps==o.linearTaps&&naturalTaps==o.naturalTaps&&spectralFft==o.spectralFft&&character==o.character&&oversampling==o.oversampling;}
 bool operator!=(const Structural& o)const noexcept{return !(*this==o);}
};
inline Structural structuralOf(const AdvancedConfig& a)noexcept{return {a.linearPhaseTaps,a.naturalPhaseTaps,a.spectralFFT,a.character,a.oversampling};}
inline void applyStructural(AdvancedConfig& a,const Structural& s)noexcept{
 a.linearPhaseTaps=s.linearTaps;a.naturalPhaseTaps=s.naturalTaps;a.spectralFFT=s.spectralFft;a.character=s.character;a.oversampling=s.oversampling;
}

// A state as an engine with other structural settings can run it: without the linear-phase design cuts/shelves have 6 dB/oct steps (no Brickwall) and bell/bandpass have 12 dB/oct steps.
inline void fitStructural(PluginConfig& c,const Structural& s)noexcept{
 applyStructural(c.advanced,s);
 if(s.linearTaps)return;
 for(auto& b:c.bands)if(b&&dsp::supportsSlope(b->type)){
  if(b->type==dsp::FilterType::LowCut||b->type==dsp::FilterType::HighCut)b->brickwall=false;
  b->cutSlope=dsp::sectionSlope(b->type,b->cutSlope);
 }
}
class PresetManager {
 std::uint32_t nextBandId_=1; // persistent band ids are never reused, also across undo/redo and recall
 double fs_;dsp::SnapshotHistory<PluginConfig,StepFields> history_;std::unique_ptr<EQEngine> engine_;bool analyzerEnabled_=false;
 // With a latency budget the limiter is padded so that the engine always has exactly this delay. Without one it has the delay of its
 // settings, and a live change may only touch the bands, the dynamics and the output.
 std::optional<std::size_t> budget_;
 // history_ holds the REQUESTED config; applied_ is what the running engine was given. They differ in the structural settings until
 // a rebuild, and in the limiter topology while its delay does not fit the fixed budget. chainLatency_ is the delay of the other stages.
 PluginConfig applied_{};std::size_t chainLatency_=0;
 std::function<void()> duringDesign_{};
 void engineBuilt(const PluginConfig& s)noexcept{
  applied_=s;atRate(applied_,fs_);
  chainLatency_=engine_->filterLatency();
 }
 // Structural settings wait for a rebuild, the limiter topology only when its delay does not fit the budget; every other field goes live.
 PluginConfig runnable(const PluginConfig& s)const noexcept{
  auto run=s;atRate(run,fs_);const auto running=structuralOf(applied_.advanced);
  if(structuralOf(s.advanced)!=running)fitStructural(run,running);
  const auto wanted=dsp::LookaheadLimiter::latencyFor(fs_,s.limiter);
  if(wanted&&chainLatency_+*wanted>*budget_){run.limiter.enabled=applied_.limiter.enabled;run.limiter.mode=applied_.limiter.mode;run.limiter.lookaheadMs=applied_.limiter.lookaheadMs;}
  return run;
 }
 // Every accepted configuration carries persistent band ids; new bands (id 0) get the next id.
 bool stageIds(PluginConfig& s)const noexcept{
  if(s.nextBandId<nextBandId_)s.nextBandId=nextBandId_;
  return dsp::assignBandIds(s.bands,s.nextBandId);
 }
 // Delta is a way to listen, not a part of the sound: Undo, Redo and A/B leave it as it is now.
 PluginConfig listened(PluginConfig entry)const noexcept{entry.output.delta=state().output.delta;return entry;}
 PluginConfig initialIds(PluginConfig s){
  if(!stageIds(s))throw std::invalid_argument("band id exhausted");
  nextBandId_=s.nextBandId;
  return s;
 }
 void accept(const PluginConfig& s,std::uint64_t group=0,bool step=true,const PluginConfig* moved=nullptr)noexcept{
  if(s.nextBandId>nextBandId_)nextBandId_=s.nextBandId;
  if(step&&moved)history_.follow(*moved);
  if(step)history_.commit(s,group);else history_.follow(s);
 }
 bool replaceStopped(const PluginConfig& s){
  try{auto next=prepareEngine(fs_,s,budget_);if(!next)return false;next->configureAnalyzerStopped(analyzerEnabled_);engine_=std::move(next);engineBuilt(s);return true;}catch(const std::exception&){return false;}
 }
 // One transaction of the running engine; `run` may differ from applied_ only in settings that leave its latency alone.
 bool enqueue(const PluginConfig& run)noexcept{
  try{const EQEngine::LiveSettings settings{run.limiter,run.advanced.spectral,run.ditherBits,run.staticGainScale};
   if(!engine_->enqueueLiveTransaction(run.bands,run.output,&run.dynamics,&settings,duringDesign_))return false;
  }catch(const std::exception&){return false;}
  applied_=run;return true;
 }
 bool enqueueLive(const PluginConfig& s,bool withDynamics=false)noexcept{
  if(budget_)return submitPadded(s);
  if(!dsp::validBandState(fs_,s.bands)||!sameNonLiveState(state(),s,withDynamics))return false;
  auto run=s;atRate(run,fs_);return enqueue(run);
 }
public:
 static constexpr std::size_t maxLatencyBudget=1048576;
 explicit PresetManager(double fs,const PluginConfig& initial={},std::optional<std::size_t> latencyBudget={}):fs_(fs),history_(initialIds(initial)),budget_(latencyBudget){
  if(budget_&&*budget_>maxLatencyBudget)throw std::invalid_argument("latency budget");
  if(!replaceStopped(history_.current()))throw std::invalid_argument("plugin configuration, or its latency exceeds the budget");
 }
 // Called on the control thread now and then while a live edit designs a phase filter, for work that cannot wait: a queue that fills up.
 // It must not commit anything.
 void duringDesign(std::function<void()> work){duringDesign_=std::move(work);}
 // True while the requested limiter needs another delay than the running engine has; only a stopped rebuild applies it.
 bool latencyPending()const noexcept{
  if(!budget_)return false;
  const auto wanted=dsp::LookaheadLimiter::latencyFor(fs_,state().limiter);
  return wanted&&chainLatency_+*wanted!=*budget_;
 }
 // Control thread: the replacement of this manager takes the undo history, the A/B store and the band id high-water mark.
 // Each entry keeps its own structural settings. This manager stays usable: the offer may be withdrawn.
 void handOver(PresetManager& next)const{
  next.history_.adopt(history_);next.nextBandId_=std::max(next.nextBandId_,nextBandId_);
 }
 const PluginConfig& state()const noexcept{return history_.current();}
 // What the running engine was given last: state() without the settings that wait for a rebuild.
 const PluginConfig& running()const noexcept{return applied_;}
 // The designed phase stage of running(), for the graph: null in Zero Latency, valid until the next call that changes the engine.
 const SignalChain::PhaseBank* phaseBank()const noexcept{return engine_->phaseBank();}
 // Preserve the allocator high-water mark when saving or replacing a manager.
 PluginConfig snapshot()const noexcept{
  auto current=state();
  current.nextBandId=nextBandId_;
  return current;
 }
 bool commit(const PluginConfig& input){auto s=input;if(!stageIds(s))return false;if(!replaceStopped(s))return false;accept(s);return true;}
 // The history records the accepted desired state. Audio applies the queued
 // transaction later; consult telemetry before claiming it was applied.
 bool commitLiveStatic(const dsp::BandState& bands,const OutputConfig& output) noexcept {
  auto next=state();next.bands=bands;next.output=output;if(!stageIds(next))return false;
  if(!enqueueLive(next,true))return false;
  accept(next);return true;
 }
 // Live split uses the same canonical split law as stopped edits. Dynamic slots
 // are rejected because a static transaction cannot migrate their detector state.
 bool auditionBand(std::size_t slot) noexcept {const auto& bands=applied_.bands;return slot<bands.size()&&bands[slot]&&engine_->enqueueAudition(bands[slot]);}
 bool listenSidechain(std::optional<std::size_t> slot) noexcept {return engine_->enqueueSidechainListen(slot);}
 bool clearAudition() noexcept {return engine_->enqueueAudition(std::nullopt);}
 bool splitLiveStatic(std::size_t source,bool midSide) noexcept {
  const auto& s=state();if(source>=s.bands.size()-1||!s.bands[source]||s.bands[source+1]||s.dynamics[source]||s.dynamics[source+1])return false;
  auto pair=dsp::splitStereoBand(*s.bands[source],midSide);if(!pair)return false;
  auto bands=s.bands;bands[source]=(*pair)[0];bands[source+1]=(*pair)[1];return commitLiveStatic(bands,s.output);
 }
 // A complete preset goes live with all dynamic slots as a single transaction. Without a latency budget it is refused if a
 // stopped-only field differs, never silently cut.
 bool commitLive(const PluginConfig& input){auto s=input;if(!stageIds(s))return false;if(!enqueueLive(s))return false;accept(s);return true;}
 // With a latency budget. The running engine takes the whole state; what it cannot take is held back by runnable().
 bool submitPadded(const PluginConfig& s)noexcept{return budget_&&enqueue(runnable(s));}
 // Without `step` the change goes live and is saved, but Undo does not know it (automation). With both in one change, `moved` is the
 // present state with the part that is no step.
 bool commitLivePadded(const PluginConfig& input,std::uint64_t group=0,bool step=true,const PluginConfig* moved=nullptr){
  auto s=input;if(!stageIds(s))return false;
  if(!submitPadded(s))return false;
  accept(s,group,step,moved);return true;
 }
 // The changes since `before` were an edit after all.
 void insertStep(const PluginConfig& before,std::uint64_t group)noexcept{history_.insertStep(before,group);}
 // False: a padded edit may have to wait for the audio thread. True: only an invalid configuration can be refused.
 bool acceptsPaddedEdit()noexcept{return budget_&&engine_->acceptsTransaction();}
 // Called by the audio endpoint while the sole control producer and the telemetry consumers are explicitly quiescent. Commands in the
 // queue are dropped, so the producer then replays what the engine was given before it goes on.
 void resetAudioQuiescent()noexcept{engine_->reset();}
 bool replay()noexcept{return enqueue(PluginConfig(applied_));}
 bool decodeAndCommitLive(const std::string& bytes){auto s=decodePluginState(fs_,bytes);return s&&commitLive(*s);}
 bool recallLiveAB(unsigned i){const auto* s=history_.abCandidate(i);return s&&commitLive(listened(*s));}
 bool undoLive(){const auto s=history_.undoTarget();if(!s)return false;const auto c=listened(*s);return enqueueLive(c)&&history_.undo(c);}
 // Fixed-latency adapter: undo / redo / A-B recall through the same padded transaction path as commitLivePadded.
 // An entry refused although the engine had room cannot be realised: it is dropped, so it does not block the ones behind it.
 // `settle` may complete the state with the values that follow from others, such as the estimated auto gain.
 template<class Settle> bool undoLivePadded(Settle&& settle){
  while(const auto s=history_.undoTarget()){auto c=listened(*s);settle(c);if(submitPadded(c))return history_.undo(c);if(!acceptsPaddedEdit())break;history_.dropUndo();}
  return false;
 }
 template<class Settle> bool redoLivePadded(Settle&& settle){
  while(const auto s=history_.redoTarget()){auto c=listened(*s);settle(c);if(submitPadded(c))return history_.redo(c);if(!acceptsPaddedEdit())break;history_.dropRedo();}
  return false;
 }
 bool undoLivePadded(){return undoLivePadded([](PluginConfig&){});}
 bool redoLivePadded(){return redoLivePadded([](PluginConfig&){});}
 // Automation moves a setting, not one side of the comparison.
 void carryAB(const PluginConfig& before,const PluginConfig& after)noexcept{history_.carryAB(before,after);}
 template<class Settle> bool recallLivePaddedAB(unsigned i,Settle&& settle){
  const auto* s=history_.abCandidate(i);if(!s)return false;
  auto c=listened(*s);settle(c);return commitLivePadded(c);
 }
 bool recallLivePaddedAB(unsigned i){return recallLivePaddedAB(i,[](PluginConfig&){});}
 bool hasAB(unsigned i)const noexcept{return history_.abCandidate(i)!=nullptr;}
 bool redoLive(){const auto s=history_.redoTarget();if(!s)return false;const auto c=listened(*s);return enqueueLive(c)&&history_.redo(c);}
 bool decodeAndCommitLiveStatic(const std::string& bytes){auto s=decodePluginState(fs_,bytes);return s&&sameNonLiveState(state(),*s)&&commitLiveStatic(s->bands,s->output);}
 bool recallLiveStaticAB(unsigned i) noexcept {const auto* s=history_.abCandidate(i);return s&&commitLiveStatic(s->bands,listened(*s).output);}
 // Live history traversal is safe only when every stopped-only setting is unchanged.
 // A rejected or saturated queue leaves the desired state and history intact.
 bool undoLiveStatic(){const auto s=history_.undoTarget();if(!s||!sameNonLiveState(state(),*s))return false;const auto c=listened(*s);return enqueueLive(c,true)&&history_.undo(c);}
 bool redoLiveStatic(){const auto s=history_.redoTarget();if(!s||!sameNonLiveState(state(),*s))return false;const auto c=listened(*s);return enqueueLive(c,true)&&history_.redo(c);}
 bool undo(){const auto s=history_.undoTarget();if(!s)return false;const auto c=listened(*s);return replaceStopped(c)&&history_.undo(c);}
 bool redo(){const auto s=history_.redoTarget();if(!s)return false;const auto c=listened(*s);return replaceStopped(c)&&history_.redo(c);}
 bool saveAB(unsigned i)noexcept{return history_.saveAB(i);}
 bool recallAB(unsigned i){const auto* s=history_.abCandidate(i);return s&&commit(listened(*s));}
 std::optional<std::string> encode()const{return encodePluginState(fs_,snapshot());}
 bool decodeAndCommit(const std::string& bytes){auto s=decodePluginState(fs_,bytes);return s&&commit(*s);}
 std::size_t latency()const noexcept{return engine_->latency();}
 // Rebuild the accepted desired state rather than discard pending live transactions.
 bool resetStopped(){return replaceStopped(PluginConfig(applied_));}
 bool process(float* l,float* r,std::size_t n,const float* el=nullptr,const float* er=nullptr)noexcept{return engine_->process(l,r,n,el,er);}
 void configureAnalyzerStopped(bool enabled) noexcept {analyzerEnabled_=enabled;engine_->configureAnalyzerStopped(enabled);}
 bool pollAnalyzer(AnalyzerPacket& packet) noexcept {return engine_->pollAnalyzer(packet);}
 bool pollTelemetry(EQTelemetry& result)noexcept{return engine_->pollTelemetry(result);}
};
}

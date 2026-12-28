#pragma once
#include <PluginState/PluginState.h>
#include <PresetManager/LiveEngineSwap.h>
#include <PresetsAutomation/PresetsAutomation.h>
#include <stdexcept>

namespace synthyboy::plugin {
// Stopped transactions own both config and active engine; a bounded live static/output subset is also available.
// Full recall can use a fixed latency budget or a host-negotiated intrinsic latency.
// All control operations have one producer; the audio callback never owns history.
struct HostNegotiatedLatency {};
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
// The nearest slope every phase mode has.
inline double coarseSlope(double s)noexcept{return std::clamp(std::floor(s/6.+.5)*6.,6.,96.);}
// A state as an engine with other structural settings can run it: without the linear-phase design a cut has whole 6 dB/oct steps and no Brickwall.
inline void fitStructural(PluginConfig& c,const Structural& s)noexcept{
 applyStructural(c.advanced,s);
 if(s.linearTaps)return;
 for(auto& b:c.bands)if(b&&(b->type==dsp::FilterType::LowCut||b->type==dsp::FilterType::HighCut)){b->brickwall=false;if(b->cutSlope>0)b->cutSlope=coarseSlope(b->cutSlope);}
}
class PresetManager {
 enum class HostIntent {Commit,Undo,Redo};
 struct PendingHost {PluginConfig state;HostIntent intent;HostLatencyRequest request;};
 std::uint32_t nextBandId_=1; // persistent band ids are never reused, also across undo/redo and recall
 double fs_;dsp::SnapshotHistory<PluginConfig> history_;std::unique_ptr<EQEngine> engine_;std::unique_ptr<LiveEngineSwap> swap_;bool analyzerEnabled_=false;
 std::optional<PendingHost> pendingHost_;
 // history_ holds the REQUESTED config; applied_ is what the running engine was given. They differ in the structural settings until
 // a rebuild, and in the limiter topology while its delay does not fit the fixed budget. chainLatency_ is the delay of the other stages.
 PluginConfig applied_{};std::size_t chainLatency_=0;
 bool fixedBudget()const noexcept{return swap_&&!swap_->negotiatedLatency();}
 void engineBuilt(const PluginConfig& s)noexcept{
  applied_=s;atRate(applied_,fs_);
  if(fixedBudget())chainLatency_=swap_->engineLatency()-dsp::LookaheadLimiter::latencyFor(fs_,s.limiter).value_or(0);
 }
 // Structural settings wait for a rebuild, the limiter topology only when its delay does not fit the budget; every other field goes live.
 PluginConfig runnable(const PluginConfig& s)const noexcept{
  auto run=s;atRate(run,fs_);const auto running=structuralOf(applied_.advanced);
  if(structuralOf(s.advanced)!=running)fitStructural(run,running);
  const auto wanted=dsp::LookaheadLimiter::latencyFor(fs_,s.limiter);
  if(wanted&&chainLatency_+*wanted>swap_->latency()){run.limiter.enabled=applied_.limiter.enabled;run.limiter.mode=applied_.limiter.mode;run.limiter.lookaheadMs=applied_.limiter.lookaheadMs;}
  return run;
 }
 // Every accepted configuration carries persistent band ids; new bands (id 0) get the next id.
 bool stageIds(PluginConfig& s)const noexcept{
  if(s.nextBandId<nextBandId_)s.nextBandId=nextBandId_;
  return dsp::assignBandIds(s.bands,s.nextBandId);
 }
 PluginConfig initialIds(PluginConfig s){
  if(!stageIds(s))throw std::invalid_argument("band id exhausted");
  nextBandId_=s.nextBandId;
  return s;
 }
 void accept(const PluginConfig& s,std::uint64_t group=0,bool step=true)noexcept{
  if(s.nextBandId>nextBandId_)nextBandId_=s.nextBandId;
  if(step)history_.commit(s,group);else history_.follow(s);
 }
 bool replaceStopped(const PluginConfig& s){if(pendingHost_)return false;if(swap_){try{const auto budget=swap_->negotiatedLatency()?std::optional<std::size_t>{}:std::optional<std::size_t>{swap_->latency()};auto next=std::make_unique<LiveEngineSwap>(fs_,s,budget,swap_->nextTokenSeed());next->configureAnalyzerStopped(analyzerEnabled_);swap_=std::move(next);engineBuilt(s);return true;}catch(const std::exception&){return false;}}auto next=prepareEngine(fs_,s);if(!next)return false;next->configureAnalyzerStopped(analyzerEnabled_);engine_=std::move(next);return true;}
 bool enqueueStatic(const PluginConfig& s)noexcept{if(pendingHost_||!(swap_?swap_->submit(s):engine_->enqueueLiveTransaction(s.bands,s.output,&s.dynamics)))return false;applied_=s;return true;}
 std::optional<HostLatencyRequest> requestHost(const PluginConfig& s,HostIntent intent,bool requireLatencyChange=true)noexcept {
  if(!swap_||pendingHost_)return {};
  auto n=s;if(!stageIds(n))return {};
  auto request=requireLatencyChange?swap_->requestHostLatency(n):swap_->requestScheduled(n);if(request)pendingHost_=PendingHost{n,intent,*request};return request;
 }
public:
 explicit PresetManager(double fs,const PluginConfig& initial={},std::optional<std::size_t> fixedLatencyBudget={}):fs_(fs),history_(initialIds(initial)){if(fixedLatencyBudget)swap_=std::make_unique<LiveEngineSwap>(fs,history_.current(),*fixedLatencyBudget);else engine_=prepareEngine(fs,history_.current());if(!swap_&&!engine_)throw std::invalid_argument("plugin configuration");engineBuilt(history_.current());}
 PresetManager(double fs,const PluginConfig& initial,HostNegotiatedLatency):fs_(fs),history_(initialIds(initial)),swap_(std::make_unique<LiveEngineSwap>(fs,history_.current(),std::nullopt)){engineBuilt(history_.current());}
 // True while the requested limiter needs another delay than the running engine has; only a stopped rebuild applies it.
 bool latencyPending()const noexcept{
  if(!fixedBudget())return false;
  const auto wanted=dsp::LookaheadLimiter::latencyFor(fs_,state().limiter);
  return wanted&&chainLatency_+*wanted!=swap_->latency();
 }
 // Control thread: the replacement of this manager takes the undo history, the A/B store and the band id high-water mark.
 // Each entry keeps its own structural settings. This manager stays usable: the offer may be withdrawn.
 void handOver(PresetManager& next)const{
  next.history_.adopt(history_);next.nextBandId_=std::max(next.nextBandId_,nextBandId_);
 }
 bool fullLiveEnabled()const noexcept{return static_cast<bool>(swap_);}
 bool hostNegotiatedLatency()const noexcept{return swap_&&swap_->negotiatedLatency();}
 bool fullRecallBusy()noexcept{return pendingHost_.has_value()||(swap_&&swap_->busy());}
 // Different-latency recall is a two-phase control request plus an audio-boundary
 // acknowledgement. Desired history changes only after the control owner polls
 // the successful completion. Same-latency recalls still use commitLive/undoLive.
 std::optional<HostLatencyRequest> requestHostRecall(const PluginConfig& s)noexcept{return requestHost(s,HostIntent::Commit);}
 // General full-state automation for prewarmed structural changes, including
 // FIR coefficients, FFT size and oversampling. A single request is in flight.
 std::optional<HostLatencyRequest> requestScheduledAutomation(const PluginConfig& s)noexcept{return requestHost(s,HostIntent::Commit,false);}
 std::optional<HostLatencyRequest> requestHostUndo()noexcept{const auto* s=history_.undoCandidate();return s?requestHost(*s,HostIntent::Undo):std::nullopt;}
 std::optional<HostLatencyRequest> requestHostRedo()noexcept{const auto* s=history_.redoCandidate();return s?requestHost(*s,HostIntent::Redo):std::nullopt;}
 std::optional<HostLatencyRequest> requestHostAB(unsigned slot)noexcept{const auto* s=history_.abCandidate(slot);return s?requestHostRecall(*s):std::nullopt;}
 std::optional<HostLatencyRequest> requestHostEncodedRecall(const std::string& bytes){auto s=decodePluginState(fs_,bytes);return s?requestHostRecall(*s):std::nullopt;}
 bool hostRecallReady(std::uint32_t token)const noexcept{return swap_&&swap_->ready(token);}
 bool cancelHostRecall(std::uint32_t token)noexcept{return pendingHost_&&pendingHost_->request.token==token&&swap_->cancel(token);}
 // If the host stops callbacks before a pending request can be cancelled by
 // audio, it may explicitly discard it after ALL endpoints have stopped.
 // Already-applied completions are reconciled first. Tokens never restart.
 bool abortHostRecallStopped(){
  pollHostRecall();if(!pendingHost_)return true;
  try{const auto budget=swap_->negotiatedLatency()?std::optional<std::size_t>{}:std::optional<std::size_t>{swap_->latency()};auto next=std::make_unique<LiveEngineSwap>(fs_,state(),budget,swap_->nextTokenSeed());next->configureAnalyzerStopped(analyzerEnabled_);swap_=std::move(next);pendingHost_.reset();return true;}catch(const std::exception&){return false;}
 }
 std::optional<HostLatencyOutcome> pollHostRecall()noexcept {
  if(!pendingHost_||!swap_)return {};
  auto result=swap_->takeOutcome();if(!result||result->token!=pendingHost_->request.token)return {};
  if(result->applied){switch(pendingHost_->intent){case HostIntent::Commit:accept(pendingHost_->state);break;case HostIntent::Undo:history_.undo();break;case HostIntent::Redo:history_.redo();break;}applied_=state();}
  pendingHost_.reset();return result;
 }
 const PluginConfig& state()const noexcept{return history_.current();}
 // What the running engine was given last: state() without the settings that wait for a rebuild.
 const PluginConfig& running()const noexcept{return applied_;}
 // The designed phase stage of running(), for the graph: null in Zero Latency, valid until the next call that changes the engine.
 const SignalChain::PhaseBank* phaseBank()const noexcept{return swap_?swap_->phaseBank():engine_->phaseBank();}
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
  if(!enqueueStatic(next))return false;
  accept(next);return true;
 }
 // Live split uses the same canonical split law as stopped edits. Dynamic slots
 // are rejected because a static transaction cannot migrate their detector state.
 bool auditionBand(std::size_t slot) noexcept {const auto& bands=(fixedBudget()?applied_:state()).bands;return !pendingHost_&&slot<bands.size()&&bands[slot]&&(swap_?swap_->audition(bands[slot]):engine_->enqueueAudition(bands[slot]));}
 bool listenSidechain(std::optional<std::size_t> slot) noexcept {return !pendingHost_&&(swap_?swap_->listen(slot):engine_->enqueueSidechainListen(slot));}
 bool clearAudition() noexcept {return !pendingHost_&&(swap_?swap_->audition(std::nullopt):engine_->enqueueAudition(std::nullopt));}
 bool splitLiveStatic(std::size_t source,bool midSide) noexcept {
  const auto& s=state();if(source>=s.bands.size()-1||!s.bands[source]||s.bands[source+1]||s.dynamics[source]||s.dynamics[source+1])return false;
  auto pair=dsp::splitStereoBand(*s.bands[source],midSide);if(!pair)return false;
  auto bands=s.bands;bands[source]=(*pair)[0];bands[source+1]=(*pair)[1];return commitLiveStatic(bands,s.output);
 }
 // A complete serialized preset may be recalled while running only if its
 // stopped-only fields match. Never silently discard unsupported changes.
 // Compatible live recall includes all dynamic slots as a single transaction.
 // Phase/latency, limiter, spectral configuration, dither and gain scale remain fixed here;
 // the padded path (submitPadded) also edits the numeric limiter controls in place.
private:
 bool enqueueCompatibleLive(const PluginConfig& s){if(pendingHost_||!(swap_?swap_->submit(s):sameNonLiveState(state(),s,false)&&engine_->enqueueLiveTransaction(s.bands,s.output,&s.dynamics)))return false;applied_=s;return true;}
public:
 bool commitLive(const PluginConfig& input){auto s=input;if(!stageIds(s))return false;if(!enqueueCompatibleLive(s))return false;accept(s);return true;}
 // Fixed-latency adapter entry point: retain histories for compatible edits,
 // and use the existing warmed swap only for structural changes.
 bool submitPadded(const PluginConfig& s){
  if(!fixedBudget()||pendingHost_)return false;
  const auto run=runnable(s);
  if(!(sameNonLiveState(applied_,run,false,false)?swap_->submitCompatible(run):swap_->submit(run)))return false;
  applied_=run;return true;
 }
 // Without `step` the change goes live and is saved, but Undo does not know it (automation).
 bool commitLivePadded(const PluginConfig& input,std::uint64_t group=0,bool step=true){
  auto s=input;if(!stageIds(s))return false;
  if(!submitPadded(s))return false;
  accept(s,group,step);return true;
 }
 // The changes since `before` were an edit after all.
 void insertStep(const PluginConfig& before,std::uint64_t group)noexcept{history_.insertStep(before,group);}
 // False: a padded edit may have to wait for the audio thread. True: only an invalid configuration can be refused.
 bool acceptsPaddedEdit()noexcept{return swap_&&!swap_->negotiatedLatency()&&!pendingHost_&&swap_->acceptsEdit();}
 bool resetPaddedAudioQuiescent()noexcept{return swap_&&swap_->resetFixedAudioQuiescent();}
 bool replayPaddedState()noexcept{
  if(!swap_||swap_->negotiatedLatency()||pendingHost_)return false;
  // Phase designs reject in-place transactions. Use the fixed-budget
  // replacement path on the control thread, without adding an undo entry.
  const auto& a=applied_.advanced;
  if(a.linearPhaseTaps||a.naturalPhaseTaps)return swap_->submit(applied_);
  return swap_->submitCompatible(applied_);
 }
 bool decodeAndCommitLive(const std::string& bytes){auto s=decodePluginState(fs_,bytes);return s&&commitLive(*s);}
 bool recallLiveAB(unsigned i){const auto* s=history_.abCandidate(i);return s&&commitLive(*s);}
 bool undoLive(){const auto* s=history_.undoCandidate();return s&&enqueueCompatibleLive(*s)&&history_.undo();}
 // Fixed-latency adapter: undo / redo / A-B recall through the same padded transaction path as commitLivePadded.
 // An entry refused although the engine had room cannot be realised: it is dropped, so it does not block the ones behind it.
 bool undoLivePadded(){
  while(const auto* s=history_.undoCandidate()){const auto c=*s;if(submitPadded(c))return history_.undo();if(!acceptsPaddedEdit())break;history_.dropUndo();}
  return false;
 }
 bool redoLivePadded(){
  while(const auto* s=history_.redoCandidate()){const auto c=*s;if(submitPadded(c))return history_.redo();if(!acceptsPaddedEdit())break;history_.dropRedo();}
  return false;
 }
 bool recallLivePaddedAB(unsigned i){const auto* s=history_.abCandidate(i);if(!s)return false;const auto c=*s;return commitLivePadded(c);}
 bool hasAB(unsigned i)const noexcept{return history_.abCandidate(i)!=nullptr;}
 bool redoLive(){const auto* s=history_.redoCandidate();return s&&enqueueCompatibleLive(*s)&&history_.redo();}
 bool decodeAndCommitLiveStatic(const std::string& bytes){auto s=decodePluginState(fs_,bytes);return s&&sameNonLiveState(state(),*s)&&commitLiveStatic(s->bands,s->output);}
 bool recallLiveStaticAB(unsigned i) noexcept {const auto* s=history_.abCandidate(i);return s&&commitLiveStatic(s->bands,s->output);}
 // Live history traversal is safe only when every stopped-only setting is unchanged.
 // A rejected or saturated queue leaves the desired state and history intact.
 bool undoLiveStatic(){const auto* s=history_.undoCandidate();if(!s||!sameNonLiveState(state(),*s)||!enqueueStatic(*s))return false;return history_.undo();}
 bool redoLiveStatic(){const auto* s=history_.redoCandidate();if(!s||!sameNonLiveState(state(),*s)||!enqueueStatic(*s))return false;return history_.redo();}
 bool undo(){const auto* s=history_.undoCandidate();if(!s)return false;if(!replaceStopped(*s))return false;return history_.undo();}
 bool redo(){const auto* s=history_.redoCandidate();if(!s)return false;if(!replaceStopped(*s))return false;return history_.redo();}
 bool saveAB(unsigned i)noexcept{return !pendingHost_&&history_.saveAB(i);}
 bool recallAB(unsigned i){const auto* s=history_.abCandidate(i);return s&&commit(*s);}
 std::optional<std::string> encode()const{return encodePluginState(fs_,snapshot());}
 bool decodeAndCommit(const std::string& bytes){auto s=decodePluginState(fs_,bytes);return s&&commit(*s);}
 std::size_t latency()const noexcept{return swap_?swap_->latency():engine_->latency();}
 // Rebuild the accepted desired state rather than discard pending live transactions.
 bool resetStopped(){return replaceStopped(fixedBudget()?PluginConfig(applied_):state());}
 // Direct-engine mode only. Audio endpoint calls this while the sole control
 // producer is explicitly quiescent. Pending commands are discarded; the
 // producer must then replay the canonical desired state before resuming edits.
 bool resetDirectAudioQuiescent() noexcept {
  if(swap_||!engine_)return false;
  engine_->reset();return true;
 }
 // Control producer only; replay without adding a duplicate undo entry.
 bool replayDirectState() noexcept {
  return !swap_&&!pendingHost_&&engine_->enqueueLiveTransaction(state().bands,state().output,&state().dynamics);
 }
 bool process(float* l,float* r,std::size_t n,const float* el=nullptr,const float* er=nullptr)noexcept{return swap_?swap_->process(l,r,n,el,er):engine_->process(l,r,n,el,er);}
 bool processHostBoundary(float* l,float* r,std::size_t n,std::uint32_t token,std::size_t acknowledgedLatency,const float* el=nullptr,const float* er=nullptr)noexcept{return swap_&&swap_->processHostBoundary(l,r,n,token,acknowledgedLatency,el,er);}
 bool processScheduledAutomation(float* l,float* r,std::size_t n,std::uint32_t token,std::size_t offset,std::size_t acknowledgedLatency,const float* el=nullptr,const float* er=nullptr)noexcept{return swap_&&swap_->processScheduled(l,r,n,token,offset,acknowledgedLatency,el,er);}
 void configureAnalyzerStopped(bool enabled) noexcept {analyzerEnabled_=enabled;if(swap_)swap_->configureAnalyzerStopped(enabled);else engine_->configureAnalyzerStopped(enabled);}
 bool pollAnalyzer(AnalyzerPacket& packet) noexcept {return swap_?swap_->pollAnalyzer(packet):engine_->pollAnalyzer(packet);}
 bool pollTelemetry(EQTelemetry& result)noexcept{return swap_?swap_->pollTelemetry(result):engine_->pollTelemetry(result);}
};
}


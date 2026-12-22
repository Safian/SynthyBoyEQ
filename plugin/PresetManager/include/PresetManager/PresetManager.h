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
class PresetManager {
 enum class HostIntent {Commit,Undo,Redo};
 struct PendingHost {PluginConfig state;HostIntent intent;HostLatencyRequest request;};
 std::uint32_t nextBandId_=1; // persistent band ids are never reused, also across undo/redo and recall
 double fs_;dsp::SnapshotHistory<PluginConfig> history_;std::unique_ptr<EQEngine> engine_;std::unique_ptr<LiveEngineSwap> swap_;bool analyzerEnabled_=false;
 std::optional<PendingHost> pendingHost_;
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
 void accept(const PluginConfig& s,std::uint64_t group=0)noexcept{
  if(s.nextBandId>nextBandId_)nextBandId_=s.nextBandId;
  history_.commit(s,group);
 }
 bool replaceStopped(const PluginConfig& s){if(pendingHost_)return false;if(swap_){try{const auto budget=swap_->negotiatedLatency()?std::optional<std::size_t>{}:std::optional<std::size_t>{swap_->latency()};auto next=std::make_unique<LiveEngineSwap>(fs_,s,budget,swap_->nextTokenSeed());next->configureAnalyzerStopped(analyzerEnabled_);swap_=std::move(next);return true;}catch(const std::exception&){return false;}}auto next=prepareEngine(fs_,s);if(!next)return false;next->configureAnalyzerStopped(analyzerEnabled_);engine_=std::move(next);return true;}
 bool enqueueStatic(const PluginConfig& s)noexcept{return !pendingHost_&&(swap_?swap_->submit(s):engine_->enqueueStaticTransaction(s.bands,s.output));}
 std::optional<HostLatencyRequest> requestHost(const PluginConfig& s,HostIntent intent,bool requireLatencyChange=true)noexcept {
  if(!swap_||pendingHost_)return {};
  auto n=s;if(!stageIds(n))return {};
  auto request=requireLatencyChange?swap_->requestHostLatency(n):swap_->requestScheduled(n);if(request)pendingHost_=PendingHost{n,intent,*request};return request;
 }
public:
 explicit PresetManager(double fs,const PluginConfig& initial={},std::optional<std::size_t> fixedLatencyBudget={}):fs_(fs),history_(initialIds(initial)){if(fixedLatencyBudget)swap_=std::make_unique<LiveEngineSwap>(fs,history_.current(),*fixedLatencyBudget);else engine_=prepareEngine(fs,history_.current());if(!swap_&&!engine_)throw std::invalid_argument("plugin configuration");}
 PresetManager(double fs,const PluginConfig& initial,HostNegotiatedLatency):fs_(fs),history_(initialIds(initial)),swap_(std::make_unique<LiveEngineSwap>(fs,history_.current(),std::nullopt)){}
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
  if(result->applied){switch(pendingHost_->intent){case HostIntent::Commit:accept(pendingHost_->state);break;case HostIntent::Undo:history_.undo();break;case HostIntent::Redo:history_.redo();break;}}
  pendingHost_.reset();return result;
 }
 const PluginConfig& state()const noexcept{return history_.current();}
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
 bool auditionBand(std::size_t slot) noexcept {const auto& bands=state().bands;return !pendingHost_&&slot<bands.size()&&bands[slot]&&(swap_?swap_->audition(bands[slot]):engine_->enqueueAudition(bands[slot]));}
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
 // Phase/latency, limiter, spectral configuration, dither and gain scale remain fixed.
private:
 bool enqueueCompatibleLive(const PluginConfig& s){return !pendingHost_&&(swap_?swap_->submit(s):sameNonLiveState(state(),s,false)&&engine_->enqueueLiveTransaction(s.bands,s.output,&s.dynamics));}
public:
 bool commitLive(const PluginConfig& input){auto s=input;if(!stageIds(s))return false;if(!enqueueCompatibleLive(s))return false;accept(s);return true;}
 // Fixed-latency adapter entry point: retain histories for compatible edits,
 // and use the existing warmed swap only for structural changes.
 bool submitPadded(const PluginConfig& s){
  if(!swap_||swap_->negotiatedLatency()||pendingHost_)return false;
  if(sameNonLiveState(state(),s,false))return swap_->submitCompatible(s);
  return swap_->submit(s);
 }
 bool commitLivePadded(const PluginConfig& input,std::uint64_t group=0){
  auto s=input;if(!stageIds(s))return false;
  if(!submitPadded(s))return false;
  accept(s,group);return true;
 }
 bool resetPaddedAudioQuiescent()noexcept{return swap_&&swap_->resetFixedAudioQuiescent();}
 bool replayPaddedState()noexcept{
  if(!swap_||swap_->negotiatedLatency()||pendingHost_)return false;
  // Phase designs reject in-place transactions. Use the fixed-budget
  // replacement path on the control thread, without adding an undo entry.
  const auto& a=state().advanced;
  if(a.linearPhaseTaps||a.naturalPhaseTaps)return swap_->submit(state());
  return swap_->submitCompatible(state());
 }
 bool decodeAndCommitLive(const std::string& bytes){auto s=decodePluginState(fs_,bytes);return s&&commitLive(*s);}
 bool recallLiveAB(unsigned i){const auto* s=history_.abCandidate(i);return s&&commitLive(*s);}
 bool undoLive(){const auto* s=history_.undoCandidate();return s&&enqueueCompatibleLive(*s)&&history_.undo();}
 // Fixed-latency adapter: undo / redo / A-B recall through the same padded transaction path as commitLivePadded.
 bool undoLivePadded(){const auto* s=history_.undoCandidate();if(!s)return false;const auto c=*s;return submitPadded(c)&&history_.undo();}
 bool redoLivePadded(){const auto* s=history_.redoCandidate();if(!s)return false;const auto c=*s;return submitPadded(c)&&history_.redo();}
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
 bool resetStopped(){return replaceStopped(state());}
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


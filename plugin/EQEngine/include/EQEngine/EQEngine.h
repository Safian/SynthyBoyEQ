#pragma once
#include <SignalChain/SignalChain.h>
#include <EQEngine/AnalyzerTap.h>
#include <OutputProcessing/OutputProcessing.h>
#include <DynamicEQ/DynamicTransition.h>
#include <ParametricEQ/BandAudition.h>
#include <ParameterRegistry/SpscQueue.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <new>
#include <atomic>
#include <array>
#include <cstring>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace synthyboy::plugin {
using OutputConfig=dsp::OutputConfig;
struct EQTelemetry {float inputPeak=0,outputPeak=0;std::uint64_t block=0,acceptedCommands=0,appliedBandChanges=0,appliedTransactions=0,rejectedTransactions=0;std::array<dsp::DynamicTelemetry,dsp::ParametricEQ::capacity> dynamic{};dsp::LimiterReading limiter{};std::size_t latencySamples=0;SpectralGainSnapshot spectral{};
 // Takes over a later snapshot. The limiter keeps the deepest reduction of both, so that a short one between two reads is not lost.
 void follow(const EQTelemetry& next)noexcept{const auto deepest=limiter.deepest(next.limiter);*this=next;limiter=deepest;}
};
// Empties a telemetry queue into `result`; false leaves it as it was.
template<class Queue> bool pollLatest(Queue& queue,EQTelemetry& result)noexcept{
 bool found=false;EQTelemetry next;
 for(std::size_t i=0;i<Queue::capacity&&queue.tryPop(next);++i){if(found)result.follow(next);else result=next;found=true;}
 return found;
}
class EQEngine {
 using OutputValues=dsp::OutputProcessing::PreparedOutput;
public:
 // A full-bank scale event borrows this immutable control-owned plan. It must
 // remain alive and unchanged through the callback. No reference counting on audio.
 class GainScalePlan {friend class EQEngine;dsp::ParametricEQ::PreparedBank bands_{};double fs_=0,scale_=0;};
 // Immutable prepared event, built by the control owner for the exact engine topology.
 class AutomationEvent {
  friend class EQEngine;
  enum class Kind {Band,Output,Dynamic,Spectral,Limiter,Dither,Character,GainScale};
  Kind kind_=Kind::Output;std::size_t offset_=0,slot_=0,ramp_=0;double fs_=0,scale_=0;
  dsp::ParametricEQ::PreparedBand band_{};OutputValues output_{};dsp::DynamicEQ dynamic_{};
  dsp::SpectralDynamics::PreparedConfig spectral_{};dsp::LookaheadLimiter::PreparedControls limiter_{};
  int bits_=0;dsp::CharacterMode character_=dsp::CharacterMode::Clean;const GainScalePlan* scalePlan_=nullptr;
 public:std::size_t offset()const noexcept{return offset_;}
 };
 static constexpr std::size_t maxAutomationEvents=256;
private:
 struct Command {enum class Kind {Band,Output,Transaction,Audition,Listen};Kind kind=Kind::Band;std::size_t slot=0;dsp::ParametricEQ::PreparedBand band{};OutputValues output{};std::optional<dsp::BandAuditionPlan> audition{};};
 using DynamicBank=std::array<std::optional<dsp::DynamicConfig>,dsp::ParametricEQ::capacity>;
 struct StaticTransaction {dsp::ParametricEQ::PreparedBank bands{};OutputValues output{};bool replaceDynamics=false;bool phaseOnly=false;std::optional<dsp::LookaheadLimiter::PreparedControls> limiter{};dsp::LimiterStage* limiterStage=nullptr;std::optional<dsp::SpectralDynamics::PreparedConfig> spectral{};int ditherBits=-1;double scale=dsp::eq_parameters::scaleDefault;std::array<dsp::DynamicEQ,dsp::ParametricEQ::capacity> dynamics{};};
 struct Pending {bool present=false;dsp::ParametricEQ::PreparedBand band{};};
 static constexpr std::size_t commandBudget=32;
 dsp::ParametricEQ eq_;
 dsp::BandAudition audition_;
 bool auditionPending_=false;std::optional<dsp::BandAuditionPlan> pendingAudition_;
 std::array<dsp::DynamicTransition,dsp::ParametricEQ::capacity> dynamics_{};
 static constexpr std::size_t noListen=dsp::ParametricEQ::capacity;
 std::size_t listen_=noListen,oldListen_=noListen,listenFade_=0;std::optional<std::size_t> pendingListen_;
 // Output-side monitor crossfade: samples still in the monitor delay after monitoring ended, and the fade position.
 std::size_t monitorTail_=0,monitorMix_=0;
 // prepare/reset/stopped configuration require both threads stopped. fs_ is immutable during streaming.
 double fs_=48000;std::size_t fadeSamples_=240,settleLimit_=9600;
 // The scale of the newest bank: of a transaction from the moment it is queued, of an event from the moment audio applies it. The two
 // never run at once. The control producer reads this, never a concurrently modified bank field.
 std::atomic<double> publishedScale_{dsp::eq_parameters::scaleDefault};
 SpscQueue<Command,128> commands_;
 SpscQueue<StaticTransaction,4> transactions_;
 bool transactionPending_=false;
 // The slot a started transaction goes on with. Its slots change one after the other: a fade runs a band twice, and 24 of them at once
 // would double the callback.
 static constexpr std::size_t maxFades=4;
 std::optional<std::size_t> nextSlot_;
 // Both owners quiescent. The control owner counts on the limiter that a transaction brings, so that one stays.
 void dropTransactions()noexcept{while(const auto* tx=transactions_.front()){if(tx->limiterStage)output_.exchangeLimiter(tx->limiterStage,0);transactions_.release();}transactionPending_=false;nextSlot_.reset();}
 // Built in the queue: with 24 dynamic stages it is too large for the stack of a control thread, and audio need not copy it.
 StaticTransaction* newTransaction()noexcept{auto* tx=transactions_.claim();return tx?::new(static_cast<void*>(tx)) StaticTransaction{}:nullptr;}
 SpscQueue<EQTelemetry,32> telemetry_;
 std::array<Pending,dsp::ParametricEQ::capacity> pending_{};
 dsp::OutputProcessing output_;
 SignalChain signal_;
 AnalyzerTap analyzer_;
 std::uint64_t block_=0,accepted_=0,applied_=0,appliedTransactions_=0,rejectedTransactions_=0;
 // A dynamic stage that belongs to the band of its slot runs that band in one piece with its moving gain, and the static filter
 // rests. In the phase modes the static bands are in the FIR, so there each stage stays behind them. Bands are carried from a
 // stopped configuration or a transaction on; any other change of such a slot can only end it.
 struct Carried {bool before=false;dsp::BandStates history{};std::size_t ramp=0;};
 std::array<Carried,dsp::ParametricEQ::capacity> carried_{};bool configured_=true;
 bool carriable(std::size_t i)const noexcept {
  const auto& c=dynamics_[i].config();
  return c.enabled&&!signal_.phaseDesigned()&&!eq_.linearDesignOnly()&&eq_.matches(i,c.type,c.placement,c.frequency,c.q,c.slope,c.staticGainDb);
 }
 // Around a change of a slot: what ran before it, and the form it goes on with, over `ramp` samples. A static filter that comes back
 // starts from the poles of a band at another gain. With `wait` it settles before it is heard, else a steep low band would ring.
 void noteCarried(std::size_t i,bool start)noexcept {auto& c=carried_[i];c.before=dynamics_[i].whole();c.ramp=0;if(c.before)c.history=dynamics_[i].history();else if(start)c.history=eq_.history(i);}
 void settleCarried(std::size_t i,bool start,std::size_t ramp,bool wait=true)noexcept {
  const auto& c=carried_[i];auto& d=dynamics_[i];const bool carry=(c.before||start)&&carriable(i);
  d.setWhole(carry,ramp);
  if(carry&&!c.before)d.resume(c.history);
  if(c.before){eq_.settle(i);if(!carry){eq_.resume(i,c.history);if(wait)d.wait(eq_.settlingSamples(i,settleLimit_));}}
 }
 // A stopped configuration takes effect with the next block.
 void checkCarried()noexcept {
  for(std::size_t i=0;i<dynamics_.size();++i){
   if(eq_.transitioning(i)||dynamics_[i].transitioning()||(!configured_&&!dynamics_[i].whole())||dynamics_[i].whole()==carriable(i))continue;
   noteCarried(i,true);settleCarried(i,configured_,0);
  }
  configured_=false;
 }
 // One band with its dynamic part over a block.
 void processSlot(std::size_t i,double* l,double* r,const double* preL,const double* preR,const double* extL,const double* extR,std::size_t n)noexcept {
  auto& d=dynamics_[i];const bool front=!signal_.phaseDesigned();
  if(!d.enabled()){if(front)eq_.processBand(i,l,r,n);return;}
  d.process(l,r,preL,preR,extL,extR,n,[&](bool previous,double* x,double* y,std::size_t m){if(!front)return;if(previous)eq_.processPrevious(i,x,y,m);else eq_.processBand(i,x,y,m);});
  if(d.whole()&&!d.transitioning())eq_.settle(i);   // it faded out behind the dynamic stage
 }
 void consume() noexcept {
  Command c;
  for(std::size_t i=0;i<commandBudget&&!transactionPending_&&commands_.tryPop(c);++i){
   ++accepted_;
   if(c.kind==Command::Kind::Transaction)transactionPending_=true;
   else if(c.kind==Command::Kind::Output)output_.applyPrepared(c.output,fadeSamples_);
   else if(c.kind==Command::Kind::Audition){auditionPending_=true;pendingAudition_=c.audition;}
   else if(c.kind==Command::Kind::Listen)pendingListen_=c.slot;
   else pending_[c.slot]={true,c.band};
  }
  for(std::size_t i=0;i<pending_.size();++i){auto& p=pending_[i];if(p.present&&!eq_.transitioning(i)&&!(dynamics_[i].whole()&&dynamics_[i].transitioning())){noteCarried(i,false);if(eq_.applyPrepared(i,p.band,fadeSamples_))++applied_;settleCarried(i,false,fadeSamples_);p.present=false;}}
  if(auditionPending_&&!audition_.transitioning()){audition_.apply(pendingAudition_,fadeSamples_);auditionPending_=false;}
  if(pendingListen_&&!listenFade_){if(*pendingListen_!=listen_){oldListen_=listen_;listen_=*pendingListen_;listenFade_=fadeSamples_;}pendingListen_.reset();}
  if(transactionPending_&&!nextSlot_){
   // Barrier: all older band changes complete before the transaction; later
   // commands remain in the FIFO until a subsequent callback.
   for(std::size_t i=0;i<pending_.size();++i)if(pending_[i].present||eq_.transitioning(i)||dynamics_[i].transitioning())return;
   const auto* tx=transactions_.front();
   if(tx&&(tx->phaseOnly||eq_.stageBank(tx->bands,tx->scale))){
    output_.applyPrepared(tx->output,fadeSamples_);
    if(tx->limiterStage)output_.exchangeLimiter(tx->limiterStage,fadeSamples_);
    if(tx->limiter)output_.applyLimiterControls(*tx->limiter,fadeSamples_);
    if(tx->spectral)signal_.scheduleSpectral(*tx->spectral);
    if(tx->ditherBits>=0)output_.configureDither(tx->ditherBits);
    nextSlot_=0;
   }else{
    ++rejectedTransactions_;   // the producer's checks make this impossible
    if(tx){if(tx->limiterStage)output_.exchangeLimiter(tx->limiterStage,fadeSamples_);transactions_.release();}
    transactionPending_=false;
   }
  }
 }
 // Audio, between two sections of a block: the next slots of the running transaction, as long as few enough fades run.
 void continueTransaction(std::size_t fade) noexcept {
  if(!nextSlot_||(fade&&signal_.phaseChanging()))return;   // the static bands of a phase mode first
  const auto& tx=*transactions_.front();
  std::size_t fades=0;if(fade)for(std::size_t i=0;i<dynamics_.size();++i)fades+=eq_.transitioning(i)||dynamics_[i].transitioning();
  for(;*nextSlot_<dynamics_.size();++*nextSlot_){
   const std::size_t i=*nextSlot_;
   if(fades>=maxFades||(fade&&!signal_.room(fade)))return;
   noteCarried(i,!tx.phaseOnly&&(tx.replaceDynamics?tx.dynamics[i].enabled():dynamics_[i].enabled()));
   if(!tx.phaseOnly)applied_+=eq_.installStaged(i,fade);
   if(tx.replaceDynamics)dynamics_[i].applyPrepared(tx.dynamics[i],fade);
   if(!tx.phaseOnly)settleCarried(i,true,fade);
   fades+=eq_.transitioning(i)||dynamics_[i].transitioning();
  }
  ++appliedTransactions_;nextSlot_.reset();transactions_.release();transactionPending_=false;
 }
 // Each dynamic stage runs behind the band of its own slot in the same transaction.
 bool prepareDynamics(const std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity>& bands,const DynamicBank& configs,double scale,std::array<dsp::DynamicEQ,dsp::ParametricEQ::capacity>& out)const noexcept {
  for(std::size_t i=0;i<configs.size();++i)if(configs[i]&&!out[i].configure(fs_,dsp::behindBand(*configs[i],bands[i],scale)))return false;
  return true;
 }
 double controlScale()const noexcept{return publishedScale_.load(std::memory_order_acquire);}
 AutomationEvent eventAt(AutomationEvent::Kind kind,std::size_t offset)const noexcept {AutomationEvent e;e.kind_=kind;e.offset_=offset;e.fs_=fs_;return e;}
 bool applyAutomation(const AutomationEvent& e)noexcept {
  using Kind=AutomationEvent::Kind;
  const auto ramp=[&](std::size_t slot){carried_[slot].ramp=std::max(carried_[slot].ramp,e.ramp_);};
  switch(e.kind_){
  case Kind::Band:ramp(e.slot_);if(!eq_.applyPrepared(e.slot_,e.band_,e.ramp_))return false;++applied_;return true;
  case Kind::Output:output_.applyPrepared(e.output_,e.ramp_);return true;
  case Kind::Dynamic:ramp(e.slot_);return dynamics_[e.slot_].applyPrepared(e.dynamic_,e.ramp_);
  case Kind::Spectral:return signal_.scheduleSpectral(e.spectral_);
  case Kind::Limiter:return output_.applyLimiterControls(e.limiter_,e.ramp_);
  case Kind::Dither:return output_.configureDither(e.bits_);
  case Kind::Character:return signal_.setCharacter(e.character_);
  case Kind::GainScale:{for(std::size_t i=0;i<carried_.size();++i)ramp(i);const auto changed=eq_.applyPreparedBank(e.scalePlan_->bands_,e.ramp_,e.scalePlan_->scale_);if(!changed)return false;applied_+=*changed;publishedScale_.store(eq_.gainScale(),std::memory_order_release);return true;}
  }return false;
 }
 static bool finiteBlock(const float* data,std::size_t n)noexcept{
  std::size_t i=0;
#if defined(__ARM_NEON) || defined(__aarch64__)
  const uint32x4_t expMask=vdupq_n_u32(0x7f800000u);
  for(;i+4<=n;i+=4){
   const uint32x4_t bad=vceqq_u32(vandq_u32(vld1q_u32(reinterpret_cast<const std::uint32_t*>(data+i)),expMask),expMask);
   const uint32x2_t any2=vorr_u32(vget_low_u32(bad),vget_high_u32(bad));
   if((vget_lane_u32(any2,0)|vget_lane_u32(any2,1))!=0)return false;
  }
#endif
  for(;i<n;++i)if(!std::isfinite(data[i]))return false;
  return true;
 }
 static float finiteFloat(double x) noexcept {return std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max()?static_cast<float>(x):0.f;}
public:
 bool prepare(double fs) {if(!std::atomic<double>::is_always_lock_free||!std::isfinite(fs)||fs<8000||fs>768000||!eq_.prepare(fs)||!output_.prepare(fs))return false;configured_=true;signal_=SignalChain{};publishedScale_.store(eq_.gainScale(),std::memory_order_release);audition_.reset();auditionPending_=false;pendingAudition_.reset();listen_=oldListen_=noListen;listenFade_=0;pendingListen_.reset();monitorTail_=monitorMix_=0;analyzer_.configureStopped(false);fs_=fs;fadeSamples_=static_cast<std::size_t>(std::ceil(fs*.005));settleLimit_=static_cast<std::size_t>(fs*.2);commands_.resetStopped();transactions_.resetStopped();transactionPending_=false;nextSlot_.reset();telemetry_.resetStopped();pending_={};for(auto& d:dynamics_)d={};block_=accepted_=applied_=appliedTransactions_=rejectedTransactions_=0;return true;}
 dsp::ParametricEQ& bands() noexcept {return eq_;} // stopped access only
 const dsp::ParametricEQ& bands() const noexcept {return eq_;} // stopped access only
 bool configureOutput(OutputConfig x) noexcept {OutputValues v;if(!dsp::OutputProcessing::prepareOutput(x,v))return false;output_.applyPrepared(v,0);return true;} // stopped only
 // Stopped only. With `delay` the limiter is padded to that many samples.
 bool configureLimiter(const dsp::LimiterConfig& c,std::optional<std::size_t> delay={}){return output_.configureLimiter(c,delay);}
 bool configureDither(int bits)noexcept{return output_.configureDither(bits);} // stopped only
 bool configureAdvanced(const AdvancedConfig& c){if(!signal_.configure(fs_,eq_,c))return false;reset();return true;} // stopped only
 bool linearPhase()const noexcept{return signal_.linearPhase();}
 bool naturalPhase()const noexcept{return signal_.naturalPhase();}
 // Control producer only: the newest designed phase stage, null in Zero Latency. Valid until the next transaction.
 const SignalChain::PhaseBank* phaseBank()const noexcept{return signal_.phaseBank();}
 bool configureGainScaleStopped(double percent) noexcept {if(signal_.phaseDesigned()||!eq_.setGainScaleStopped(percent))return false;configured_=true;publishedScale_.store(eq_.gainScale(),std::memory_order_release);commands_.resetStopped();dropTransactions();pending_={};return true;}
 std::size_t latency()const noexcept{return signal_.latency()+output_.latency();} // stopped or immutable while running
 std::size_t filterLatency()const noexcept{return signal_.latency();} // delay between the filter taps
 bool configureDynamic(std::size_t slot,const dsp::DynamicConfig& c) noexcept {configured_=true;return slot<dynamics_.size()&&dynamics_[slot].configure(fs_,c);} // stopped only
 // One control producer. Prepare coefficients on that producer; false means invalid or queue full, caller may retry.
 std::optional<AutomationEvent> prepareBandAutomation(std::size_t offset,std::size_t slot,const std::optional<dsp::BandConfig>& band,std::optional<std::size_t> ramp={},std::optional<double> expectedScale={})const noexcept {
  auto e=eventAt(AutomationEvent::Kind::Band,offset);e.slot_=slot;e.ramp_=ramp.value_or(fadeSamples_);e.scale_=expectedScale.value_or(controlScale());
  if(signal_.phaseDesigned()||eq_.linearDesignOnly()||slot>=dsp::ParametricEQ::capacity||e.ramp_>fs_*10||!dsp::ParametricEQ::validGainScale(e.scale_))return {};
  if(band){if(!dsp::ParametricEQ::prepareBand(fs_,*band,e.band_,e.scale_))return {};}else e.band_=dsp::ParametricEQ::prepareRemoval(fs_);return e;
 }
 std::optional<AutomationEvent> prepareOutputAutomation(std::size_t offset,const OutputConfig& config,std::optional<std::size_t> ramp={})const noexcept {auto e=eventAt(AutomationEvent::Kind::Output,offset);e.ramp_=ramp.value_or(fadeSamples_);if(e.ramp_>fs_*10||!dsp::OutputProcessing::prepareOutput(config,e.output_))return {};return e;}
 std::optional<AutomationEvent> prepareDynamicAutomation(std::size_t offset,std::size_t slot,const std::optional<dsp::DynamicConfig>& config,std::optional<std::size_t> ramp={})const noexcept {
  auto e=eventAt(AutomationEvent::Kind::Dynamic,offset);e.slot_=slot;e.ramp_=ramp.value_or(fadeSamples_);if(slot>=dsp::ParametricEQ::capacity||e.ramp_>fs_*10||(config&&!e.dynamic_.configure(fs_,*config)))return {};return e;
 }
 // Frame controls are timestamped at the input sample, applied at the next STFT frame.
 std::optional<AutomationEvent> prepareSpectralAutomation(std::size_t offset,const dsp::SpectralConfig& config)const noexcept {auto p=signal_.prepareSpectral(config);if(!p)return {};auto e=eventAt(AutomationEvent::Kind::Spectral,offset);e.spectral_=*p;return e;}
 std::optional<AutomationEvent> prepareLimiterAutomation(std::size_t offset,const dsp::LimiterConfig& config,std::size_t ramp=0)const noexcept {auto p=output_.prepareLimiterControls(config);if(!p||ramp>fs_)return {};auto e=eventAt(AutomationEvent::Kind::Limiter,offset);e.limiter_=*p;e.ramp_=ramp;return e;}
 std::optional<AutomationEvent> prepareDitherAutomation(std::size_t offset,int bits)const noexcept {if(!dsp::OutputProcessing::validDitherBits(bits))return {};auto e=eventAt(AutomationEvent::Kind::Dither,offset);e.bits_=bits;return e;}
 std::optional<AutomationEvent> prepareCharacterAutomation(std::size_t offset,dsp::CharacterMode mode)const noexcept {if(!signal_.acceptsCharacter(mode))return {};auto e=eventAt(AutomationEvent::Kind::Character,offset);e.character_=mode;return e;}
 // The control owner supplies the complete unscaled desired static bank. For
 // following same-block band events pass the new scale as expectedScale.
 std::optional<AutomationEvent> prepareGainScaleAutomation(std::size_t offset,const std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity>& bands,double scale,GainScalePlan& storage,std::optional<std::size_t> ramp={})const noexcept {
  auto e=eventAt(AutomationEvent::Kind::GainScale,offset);e.ramp_=ramp.value_or(fadeSamples_);e.scale_=scale;if(signal_.phaseDesigned()||eq_.linearDesignOnly()||e.ramp_>fs_*10||!dsp::ParametricEQ::validGainScale(scale))return {};
  GainScalePlan plan;plan.fs_=fs_;plan.scale_=scale;for(std::size_t i=0;i<bands.size();++i){if(bands[i]){if(!dsp::ParametricEQ::prepareBand(fs_,*bands[i],plan.bands_[i],scale))return {};}else plan.bands_[i]=dsp::ParametricEQ::prepareRemoval(fs_);}
  storage=plan;e.scalePlan_=&storage;return e;
 }
 bool enqueueBand(std::size_t slot,dsp::BandConfig b) noexcept {Command c;c.slot=slot;if(signal_.phaseDesigned()||eq_.linearDesignOnly()||slot>=dsp::ParametricEQ::capacity||!dsp::ParametricEQ::prepareBand(fs_,b,c.band,controlScale()))return false;return commands_.tryPush(c);}
 bool enqueueRemove(std::size_t slot) noexcept {if(signal_.phaseDesigned()||eq_.linearDesignOnly()||slot>=dsp::ParametricEQ::capacity)return false;Command c;c.slot=slot;c.band=dsp::ParametricEQ::prepareRemoval(fs_);return commands_.tryPush(c);}
 // Transient control-producer command. Snapshot of the selected input region;
 // normal processing continues under it. A clear command returns to normal.
 bool enqueueAudition(const std::optional<dsp::BandConfig>& band) noexcept {
  Command c;c.kind=Command::Kind::Audition;
  if(band){c.audition=dsp::prepareBandAudition(fs_,*band);if(!c.audition)return false;}
  return commands_.tryPush(c);
 }
 bool enqueueSidechainListen(std::optional<std::size_t> slot) noexcept {if(slot&&*slot>=noListen)return false;Command c;c.kind=Command::Kind::Listen;c.slot=slot.value_or(noListen);return commands_.tryPush(c);}
 bool enqueueOutput(OutputConfig x) noexcept {Command c;c.kind=Command::Kind::Output;if(!dsp::OutputProcessing::prepareOutput(x,c.output))return false;return commands_.tryPush(c);}
 // Full static-bank and output transaction; one producer. Phase/latency/dynamic
 // configuration remains immutable. Publish payload before its ordered FIFO marker.
 bool enqueueStaticTransaction(const std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity>& bands,const OutputConfig& output) noexcept {return enqueueLiveTransaction(bands,output,nullptr);}
 bool phaseDesigned() const noexcept { return signal_.phaseDesigned(); }
 // Control producer. While this holds, only an invalid configuration can make a live transaction fail.
 bool acceptsTransaction() noexcept {return commands_.canPush()&&transactions_.canPush()&&!(signal_.phaseDesigned()&&signal_.phaseBusy())&&!output_.limiterBusy();}
 // What a transaction can change besides bands, dynamics and output, all of it without a change of the latency.
 struct LiveSettings {dsp::LimiterConfig limiter{};dsp::SpectralConfig spectral{};int ditherBits=0;double gainScale=dsp::eq_parameters::scaleDefault;};
 // Full static/dynamic/output transaction, prepared on the single control producer. Without `settings` those stay as they are, and
 // the phase modes refuse; `between` is called now and then while they design. With them the static bands of a phase mode go into a newly designed filter, which the running one exchanges.
 bool enqueueLiveTransaction(const std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity>& bands,const OutputConfig& output,const DynamicBank* dynamics,const LiveSettings* settings=nullptr,const std::function<void()>& between={}) {
  const bool phase=signal_.phaseDesigned();
  if((phase?!settings:eq_.linearDesignOnly())||!acceptsTransaction())return false;
  auto* tx=newTransaction();if(!tx)return false;
  const double scale=settings?settings->gainScale:controlScale();
  if(!dsp::ParametricEQ::validGainScale(scale)||!dsp::OutputProcessing::prepareOutput(output,tx->output))return false;
  tx->scale=scale;tx->phaseOnly=phase;
  std::unique_ptr<SignalChain::PhaseBank> bank;
  if(phase){
   dsp::ParametricEQ design;
   if(!design.prepare(fs_)||!design.setLinearDesignOnlyStopped(signal_.linearPhase())||!design.setGainScaleStopped(scale))return false;
   for(std::size_t i=0;i<bands.size();++i)if(bands[i]&&!design.configure(i,*bands[i]))return false;
   if(!(bank=signal_.preparePhase(fs_,design,between)))return false;
  }else for(std::size_t i=0;i<bands.size();++i){if(bands[i]){if(!dsp::ParametricEQ::prepareBand(fs_,*bands[i],tx->bands[i],scale))return false;}else tx->bands[i]=dsp::ParametricEQ::prepareRemoval(fs_);}
  if(dynamics){tx->replaceDynamics=true;if(!prepareDynamics(bands,*dynamics,scale,tx->dynamics))return false;}
  if(settings){
   if(!dsp::OutputProcessing::validDitherBits(settings->ditherBits)||!dsp::SpectralDynamics::validConfig(settings->spectral))return false;
   tx->ditherBits=settings->ditherBits;tx->spectral=signal_.prepareSpectral(settings->spectral);
   // The running limiter takes new controls; another mode or lookahead needs another limiter.
   if(!(tx->limiter=output_.prepareLimiterControls(settings->limiter))&&!(tx->limiterStage=output_.submitLimiter(settings->limiter)))return false;
  }
  // Nothing below can fail under the declared single-producer contract.
  if(bank)signal_.submitPhase(std::move(bank));
  publishedScale_.store(scale,std::memory_order_release);
  transactions_.publish();
  Command c;c.kind=Command::Kind::Transaction;
  return commands_.tryPush(c);
 }
 // Single telemetry consumer. Full queue drops new snapshots, never blocks audio.
 bool pollTelemetry(EQTelemetry& result) noexcept {return pollLatest(telemetry_,result);}
 void configureAnalyzerStopped(bool enabled) noexcept {analyzer_.configureStopped(enabled);}
 bool pollAnalyzer(AnalyzerPacket& packet) noexcept {return analyzer_.poll(packet);}
 // Stopped only; keeps the output targets. A transaction that has started is finished, one still in the queue is dropped.
 void reset() noexcept {
  continueTransaction(0);
  dropTransactions();
  if(!signal_.phaseDesigned())publishedScale_.store(eq_.gainScale(),std::memory_order_release);
  configured_=true;audition_.reset();auditionPending_=false;pendingAudition_.reset();listen_=oldListen_=noListen;listenFade_=0;pendingListen_.reset();monitorTail_=monitorMix_=0;analyzer_.resetStopped();eq_.reset();output_.reset();signal_.reset();for(auto& d:dynamics_)d.reset();commands_.resetStopped();transactions_.resetStopped();transactionPending_=false;nextSlot_.reset();telemetry_.resetStopped();pending_={};}
 // In-place non-overlapping stereo float channels; control must use enqueue* while processing.
 bool process(float* l,float* r,std::size_t n,const float* externalL=nullptr,const float* externalR=nullptr) noexcept {
  return processImpl(l,r,n,externalL,externalR,nullptr,0,false);
 }
 // Host-supplied, sorted, prepared events; no asynchronous producer commands in this mode.
 // Entire list is validated before touching samples. Ramps/targets begin at the offsets; STFT targets take effect on frame boundaries.
 bool processAutomated(float* l,float* r,std::size_t n,const AutomationEvent* events,std::size_t count,const float* externalL=nullptr,const float* externalR=nullptr)noexcept {
  if(count>maxAutomationEvents||(count&&!events)||!commands_.empty()||!transactions_.empty()||transactionPending_||auditionPending_||pendingListen_)return false;
  std::array<std::size_t,dsp::ParametricEQ::capacity> available{},dynamicAvailable{};for(std::size_t i=0;i<available.size();++i){if(pending_[i].present)return false;available[i]=eq_.transitionRemaining(i);dynamicAvailable[i]=dynamics_[i].transitionRemaining();}
  // The band and the dynamic part of a carried slot change together: at the same offset, or one after the other has ended.
  struct Joint {bool whole=false;std::size_t start=0,end=0;};std::array<Joint,dsp::ParametricEQ::capacity> joint{};
  for(std::size_t i=0;i<joint.size();++i)if(dynamics_[i].whole()){joint[i]={true,n,dynamicAvailable[i]};available[i]=0;}
  const auto claim=[&](std::size_t& own,std::size_t slot,const AutomationEvent& e){
   const std::size_t end=e.offset_+e.ramp_;auto& j=joint[slot];
   if(e.offset_<own||(j.whole&&e.offset_!=j.start&&e.offset_<j.end))return false;
   if(j.whole){j.end=std::max(e.offset_==j.start?j.end:0,end);j.start=e.offset_;}
   own=end;return true;
  };
  double scale=eq_.gainScale();using Kind=AutomationEvent::Kind;
  for(std::size_t i=0;i<count;++i){const auto& e=events[i];if(e.fs_!=fs_||e.offset_>=n||(i&&e.offset_<events[i-1].offset_)||e.ramp_>std::numeric_limits<std::size_t>::max()-e.offset_)return false;
   switch(e.kind_){
   case Kind::Band:if(signal_.phaseDesigned()||eq_.linearDesignOnly()||e.scale_!=scale||e.slot_>=available.size()||!claim(available[e.slot_],e.slot_,e))return false;break;
   case Kind::Dynamic:if(e.slot_>=dynamicAvailable.size()||!claim(dynamicAvailable[e.slot_],e.slot_,e))return false;break;
   case Kind::GainScale:if(signal_.phaseDesigned()||eq_.linearDesignOnly()||!e.scalePlan_||e.scalePlan_->fs_!=fs_||e.scalePlan_->scale_!=e.scale_||!dsp::ParametricEQ::validGainScale(e.scalePlan_->scale_))return false;for(std::size_t slot=0;slot<available.size();++slot)if(!claim(available[slot],slot,e))return false;scale=e.scalePlan_->scale_;break;
   case Kind::Spectral:if(!signal_.acceptsSpectral(e.spectral_))return false;break;
   case Kind::Limiter:if(!output_.acceptsLimiter(e.limiter_))return false;break;
   case Kind::Character:if(!signal_.acceptsCharacter(e.character_))return false;break;
   case Kind::Dither:if(!dsp::OutputProcessing::validDitherBits(e.bits_))return false;break;
   case Kind::Output:break;
   }
  }
  return processImpl(l,r,n,externalL,externalR,events,count,true);
 }
private:
 bool processImpl(float* l,float* r,std::size_t n,const float* externalL,const float* externalR,const AutomationEvent* events,std::size_t count,bool automated)noexcept {
  if((eq_.linearDesignOnly()&&!signal_.linearPhase())||!l||!r||l==r||((externalL==nullptr)!=(externalR==nullptr)))return false;
  if(!n)return true;
  checkCarried();
  signal_.beginBlock(n);
  if(!automated)consume();
  if(output_.limiterWaiting()&&signal_.room(output_.exchangeSamples()))output_.startLimiter();
  analyzer_.setLatencyAudio(latency());
  analyzer_.setFilterLatency(filterLatency());
  EQTelemetry t;std::size_t eventIndex=0;
  constexpr std::size_t kSubBlock=dsp::DynamicEQ::maxBlock;static_assert(kSubBlock<=dsp::ParametricEQ::blockMax);   // processSlot
  for(std::size_t pos=0;pos<n;){
   continueTransaction(fadeSamples_);
   if(eventIndex<count&&events[eventIndex].offset_==pos){
    for(std::size_t i=0;i<dynamics_.size();++i)noteCarried(i,false);
    while(eventIndex<count&&events[eventIndex].offset_==pos){const auto& event=events[eventIndex++];if(!applyAutomation(event))return false;}
    for(std::size_t i=0;i<dynamics_.size();++i)settleCarried(i,false,carried_[i].ramp,false);
   }
   std::size_t end=std::min(n,pos+kSubBlock);
   if(automated&&eventIndex<count)end=std::min(end,std::max(pos+1,events[eventIndex].offset_));
   const bool inFinite=finiteBlock(l+pos,end-pos)&&finiteBlock(r+pos,end-pos);
   // Sample by sample where the stages meet within a sample: a reset for a non-finite input, and listening to a detector.
   if(!inFinite||listen_!=noListen||listenFade_)end=pos+1;
   const std::size_t chunk=end-pos;
   const bool extFinite=!externalL||(finiteBlock(externalL+pos,chunk)&&finiteBlock(externalR+pos,chunk));
   bool monActive=audition_.active()||audition_.transitioning()||listen_!=noListen||listenFade_!=0;
   const bool hasExt=externalL!=nullptr,stagesAfterMonitor=signal_.processesAfterMonitor();
   // Three passes over the section: the input, then one band with its dynamic part after the other, which keeps the coefficients of
   // a band in registers and its data in the nearest cache, then the stages behind them. Every stage still sees the samples in order.
   struct Between {double dryL,dryR;dsp::StereoSample pre;float rawExtL,rawExtR,inL,inR;};
   std::array<Between,kSubBlock> between;
   std::array<double,kSubBlock> mainL,mainR,detectL,detectR,sideL,sideR;std::array<bool,kSubBlock> sideValid;
   for(std::size_t i=pos;i<end;++i){
   double dryL=l[i],dryR=r[i];if(!inFinite&&(!std::isfinite(dryL)||!std::isfinite(dryR))){dryL=dryR=0;audition_.resetHistory();eq_.reset();output_.reset();signal_.reset();for(auto& d:dynamics_)d.reset();}
   t.inputPeak=std::max(t.inputPeak,static_cast<float>(std::max(std::abs(dryL),std::abs(dryR))));
   const auto pre=output_.input(dryL,dryR);double preL=pre.left,preR=pre.right;
   double extL=hasExt?externalL[i]:0,extR=hasExt?externalR[i]:0;
   const float rawExtL=finiteFloat(extL),rawExtR=finiteFloat(extR);
   if(!extFinite){if(!std::isfinite(extL))extL=0.;if(!std::isfinite(extR))extR=0.;}
   const bool extValid=signal_.alignDetector(preL,preR,extL,extR)&&hasExt;
   const std::size_t k=i-pos;
   mainL[k]=pre.left;mainR[k]=pre.right;detectL[k]=preL;detectR[k]=preR;sideL[k]=extL;sideR[k]=extR;sideValid[k]=extValid;
   between[k]={dryL,dryR,pre,rawExtL,rawExtR,static_cast<float>(dryL),static_cast<float>(dryR)};
   }
   if(signal_.phaseDesigned())signal_.staticEQ(eq_,mainL.data(),mainR.data(),chunk);
   for(std::size_t from=0,to=0;from<chunk;from=to){
    for(to=from+1;to<chunk&&sideValid[to]==sideValid[from];)++to;
    const double* side[2]={sideValid[from]?&sideL[from]:nullptr,sideValid[from]?&sideR[from]:nullptr};
    for(std::size_t d=0;d<dynamics_.size();++d)processSlot(d,&mainL[from],&mainR[from],&detectL[from],&detectR[from],side[0],side[1],to-from);
   }
   for(std::size_t i=pos;i<end;++i){
   const std::size_t k=i-pos;auto& [dryL,dryR,pre,rawExtL,rawExtR,inL,inR]=between[k];
   double a=mainL[k],b=mainR[k],preL=detectL[k],preR=detectR[k],extL=sideL[k],extR=sideR[k];const bool extValid=sideValid[k];
   double monL=a,monR=b;
   if(monActive)monActive=audition_.active()||audition_.transitioning()||listen_!=noListen||listenFade_!=0;
   audition_.process(preL,preR,monL,monR);
   const auto monitor=[&](std::size_t slot){return slot==noListen?std::array<double,2>{monL,monR}:dynamics_[slot].listenStereo();};
   if(listen_!=noListen||listenFade_){const auto target=monitor(listen_);if(listenFade_){const auto from=monitor(oldListen_);const double mix=dsp::fadeShape(static_cast<double>(fadeSamples_-listenFade_+1)/fadeSamples_);monL=from[0]+(target[0]-from[0])*mix;monR=from[1]+(target[1]-from[1])*mix;--listenFade_;}else{monL=target[0];monR=target[1];}}
   signal_.alignMonitor(monL,monR);
   signal_.advanced(a,b,extValid?&extL:nullptr,extValid?&extR:nullptr);signal_.alignDry(dryL,dryR);
   const FilterTapSample filter{finiteFloat(pre.left),finiteFloat(pre.right),finiteFloat(a),finiteFloat(b)};
   if(!stagesAfterMonitor){if(monActive){a=monL;b=monR;}}
   else if(monActive||monitorTail_||monitorMix_){
    // Fade between two aligned paths, and leave the monitor only after its delay line has drained.
    const bool hold=monActive||monitorTail_!=0;
    if(monActive)monitorTail_=signal_.monitorLatency();else if(monitorTail_)--monitorTail_;
    if(hold)monitorMix_=std::min(monitorMix_+1,fadeSamples_);else --monitorMix_;
    const double mix=dsp::fadeShape(static_cast<double>(monitorMix_)/static_cast<double>(fadeSamples_));
    a+=(monL-a)*mix;b+=(monR-b)*mix;
   }
   const auto y=output_.finish(a,b,dryL,dryR);l[i]=finiteFloat(y.left);r[i]=finiteFloat(y.right);
   t.outputPeak=std::max(t.outputPeak,std::max(std::abs(l[i]),std::abs(r[i])));
   analyzer_.push(inL,inR,l[i],r[i],rawExtL,rawExtR,hasExt,filter);
   }
   if(!(finiteBlock(l+pos,chunk)&&finiteBlock(r+pos,chunk)))for(std::size_t i=pos;i<end;++i){l[i]=finiteFloat(l[i]);r[i]=finiteFloat(r[i]);}
   pos=end;
  }
  for(std::size_t i=0;i<dynamics_.size();++i)if(dynamics_[i].enabled())t.dynamic[i]=dynamics_[i].snapshot();
  t.spectral=signal_.spectralGains();
  t.limiter=output_.takeLimiterReading();t.latencySamples=latency();
  t.block=++block_;t.acceptedCommands=accepted_;t.appliedBandChanges=applied_;t.appliedTransactions=appliedTransactions_;t.rejectedTransactions=rejectedTransactions_;telemetry_.tryPush(t);return true;
 }
};
}

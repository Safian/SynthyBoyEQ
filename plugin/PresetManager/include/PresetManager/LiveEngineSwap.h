#pragma once
#include <PluginState/PluginState.h>
#include <ParameterRegistry/SpscQueue.h>
#include <EQEngine/AnalyzerTap.h>
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <stdexcept>

namespace synthyboy::plugin {
struct HostLatencyRequest {std::uint32_t token=0;std::size_t oldSamples=0,newSamples=0,warmupSamples=0;};
struct HostLatencyOutcome {std::uint32_t token=0;bool applied=false;};
// One control producer, one audio owner, one consumer per telemetry queue.
// A fixed budget supports crossfading different intrinsic latencies. In
// negotiated mode each path uses its intrinsic latency. Different latencies
// are warmed, then switched only at a host-acknowledged callback boundary.
class LiveEngineSwap {
 struct Path {
  std::unique_ptr<EQEngine> engine;
  dsp::LookaheadBuffer left,right;
  std::size_t latency,warmup;
  std::uint32_t token;
  Path(std::unique_ptr<EQEngine> e,std::size_t budget,std::size_t warm,std::uint32_t request):engine(std::move(e)),left(budget-engine->latency()),right(budget-engine->latency()),latency(budget),warmup(warm),token(request){}
  bool process(float* l,float* r,std::size_t n,const float* el,const float* er,EQTelemetry& t)noexcept {
   if(!engine->process(l,r,n,el,er))return false;
   for(std::size_t i=0;i<n;++i){l[i]=static_cast<float>(left.process(l[i]));r[i]=static_cast<float>(right.process(r[i]));}
   EQTelemetry next;if(engine->pollTelemetry(next))t.follow(next);
   return true;
  }
 };
 static constexpr std::size_t chunkSize=256;
 double fs_;std::size_t fadeSamples_;bool negotiated_;
 // Only control accesses ownership objects and completion. Only audio accesses
 // active_/next_ and render history. 32-bit lock-free atomics publish metadata.
 std::unique_ptr<Path> owner_,pendingOwner_;
 Path* active_=nullptr;Path* next_=nullptr;
 SpscQueue<Path*,1> submissions_,retired_;
 SpscQueue<EQTelemetry,32> telemetry_;
 std::atomic<std::uint32_t> latency_{0},readyToken_{0},cancelToken_{0},startedToken_{0};
 std::uint32_t nextToken_=1;
 std::optional<HostLatencyOutcome> outcome_;
 AnalyzerTap analyzer_;
 std::size_t warm_=0,fade_=0;bool triggered_=false;
 std::uint64_t block_=0,applied_=0;
 std::array<float,chunkSize> oldL_{},oldR_{},newL_{},newR_{};
 std::array<FilterTapSample,chunkSize> filterTap_{}; // of the active path, for the analyzer packets
 std::size_t warmup(const PluginConfig& c,std::size_t latency)const noexcept {
  return std::max({latency,fadeSamples_,c.advanced.linearPhaseTaps,c.advanced.naturalPhaseTaps,c.advanced.spectralFFT});
 }
 void reclaim()noexcept {
  Path* old=nullptr;
  if(retired_.tryPop(old)&&pendingOwner_){
   const auto token=pendingOwner_->token;
   if(old==owner_.get()){owner_=std::move(pendingOwner_);if(token)outcome_=HostLatencyOutcome{token,true};}
   else if(old==pendingOwner_.get()){pendingOwner_.reset();if(token)outcome_=HostLatencyOutcome{token,false};}
  }
 }
 bool publish(std::unique_ptr<Path> p)noexcept {
  pendingOwner_=std::move(p);if(!submissions_.tryPush(pendingOwner_.get())){pendingOwner_.reset();return false;}return true;
 }
 void beginNext()noexcept{if(!next_&&submissions_.tryPop(next_)){warm_=next_->warmup;fade_=fadeSamples_;triggered_=false;}}
 void retireCancelled()noexcept {
  Path* rejected=next_;next_=nullptr;warm_=fade_=0;triggered_=false;readyToken_.store(0,std::memory_order_release);startedToken_.store(0,std::memory_order_release);cancelToken_.store(0,std::memory_order_release);retired_.tryPush(rejected);
 }
 void installNext()noexcept {
  Path* old=active_;active_=next_;next_=nullptr;warm_=fade_=0;triggered_=false;++applied_;
  latency_.store(static_cast<std::uint32_t>(active_->latency),std::memory_order_release);
  readyToken_.store(0,std::memory_order_release);startedToken_.store(0,std::memory_order_release);cancelToken_.store(0,std::memory_order_release);retired_.tryPush(old);
 }
 static float safe(float x)noexcept{return std::isfinite(x)?x:0.f;}
public:
 static constexpr std::size_t maxLatencyBudget=1048576;
 LiveEngineSwap(double fs,const PluginConfig& initial,std::optional<std::size_t> fixedBudget,std::uint32_t firstToken=1):fs_(fs),fadeSamples_(0),negotiated_(!fixedBudget),nextToken_(firstToken){
  if(!firstToken||!std::isfinite(fs)||fs<8000||fs>768000||(fixedBudget&&*fixedBudget>maxLatencyBudget))throw std::invalid_argument("live engine budget");
  auto engine=prepareEngine(fs,initial);if(!engine)throw std::invalid_argument("initial configuration");
  const auto budget=fixedBudget.value_or(engine->latency());if(engine->latency()>budget||budget>maxLatencyBudget)throw std::invalid_argument("initial configuration exceeds latency budget");
  fadeSamples_=static_cast<std::size_t>(std::ceil(fs*.005));latency_.store(static_cast<std::uint32_t>(budget),std::memory_order_relaxed);
  owner_=std::make_unique<Path>(std::move(engine),budget,warmup(initial,budget),0);active_=owner_.get();
 }
 // Destruction and stopped configuration require every endpoint stopped.
 LiveEngineSwap(const LiveEngineSwap&)=delete;
 LiveEngineSwap& operator=(const LiveEngineSwap&)=delete;
 std::size_t latency()const noexcept{return latency_.load(std::memory_order_acquire);}
 bool negotiatedLatency()const noexcept{return negotiated_;}
 std::size_t engineLatency()const noexcept{return owner_->engine->latency();} // control owner only; without the padding
 const SignalChain::PhaseBank* phaseBank()const noexcept{return (pendingOwner_?pendingOwner_:owner_)->engine->phaseBank();} // control owner only, valid until its next call
 std::uint32_t nextTokenSeed()const noexcept{return nextToken_;} // stopped/control owner only
 bool busy()noexcept {reclaim();return static_cast<bool>(pendingOwner_);}
 // Same effective latency: ordinary warmed crossfade. In negotiated mode no
 // hidden padding is added; a different intrinsic latency requires a request.
 bool submit(const PluginConfig& config)noexcept {
  reclaim();if(pendingOwner_||outcome_)return false;
  try{auto engine=prepareEngine(fs_,config);const auto budget=latency();if(!engine||engine->latency()>budget||(negotiated_&&engine->latency()!=budget))return false;
   return publish(std::make_unique<Path>(std::move(engine),budget,warmup(config,budget),0));}catch(const std::exception&){return false;}
 }
 // Fixed-budget adapters can retain the running filter and detector histories
 // for compatible edits; structural edits still use a prewarmed second path.
 bool submitCompatible(const PluginConfig& c)noexcept {
  if(negotiated_||busy()||outcome_)return false;
  if(owner_->engine->phaseDesigned())return owner_->engine->enqueuePhaseLiveTransaction(c.bands,c.output,&c.dynamics,&c.limiter);
  return owner_->engine->enqueueLiveTransaction(c.bands,c.output,&c.dynamics,&c.limiter);
 }
 bool acceptsEdit()noexcept{return !busy()&&!outcome_&&owner_->engine->acceptsTransaction();}
 // Sole audio owner, with the control producer explicitly quiescent.
 // A published ordinary swap is already accepted, so reset installs it before
 // clearing histories. No allocation, destruction or host callback here.
 bool resetFixedAudioQuiescent()noexcept {
  if(negotiated_)return false;
  beginNext();
  if(next_){if(next_->token)return false;installNext();}
  active_->engine->reset();active_->left.reset();active_->right.reset();
  analyzer_.resetStopped();analyzer_.setLatencyAudio(latency());
  telemetry_.resetStopped();return true;
 }
 // Stage a full-state event off audio; topology changes may be scheduled if
 // a path has warmed before the callback. Fixed-budget mode accepts only paths
 // within its budget. Negotiated mode requires a host ACK for differing latency.
 std::optional<HostLatencyRequest> requestScheduled(const PluginConfig& config,bool requireLatencyChange=false)noexcept {
  reclaim();if(pendingOwner_||outcome_||nextToken_==UINT32_MAX)return {};
  try{auto engine=prepareEngine(fs_,config);if(!engine)return {};const auto old=latency();const auto next=negotiated_?engine->latency():old;
   if(engine->latency()>next||next>maxLatencyBudget||(requireLatencyChange&&next==old))return {};
   const auto token=nextToken_++;const auto warm=warmup(config,next);
   if(!publish(std::make_unique<Path>(std::move(engine),next,warm,token)))return {};
   return HostLatencyRequest{token,old,next,warm};}catch(const std::exception&){return {};}
 }
 std::optional<HostLatencyRequest> requestHostLatency(const PluginConfig& config)noexcept{return negotiated_?requestScheduled(config,true):std::nullopt;}
 bool ready(std::uint32_t token)const noexcept{return token!=0&&readyToken_.load(std::memory_order_acquire)==token;}
 // Request cancellation before the host schedules its acknowledged callback.
 // Completion, not this return value, determines whether audio cancelled.
 bool cancel(std::uint32_t token)noexcept{reclaim();if(!token||!pendingOwner_||pendingOwner_->token!=token||startedToken_.load(std::memory_order_acquire)==token)return false;cancelToken_.store(token,std::memory_order_release);return true;}
 std::optional<HostLatencyOutcome> takeOutcome()noexcept{reclaim();auto result=outcome_;outcome_.reset();return result;}
 bool audition(const std::optional<dsp::BandConfig>& band)noexcept{return !busy()&&!outcome_&&owner_->engine->enqueueAudition(band);}
 bool listen(std::optional<std::size_t> slot)noexcept{return !busy()&&!outcome_&&owner_->engine->enqueueSidechainListen(slot);}
 void configureAnalyzerStopped(bool enabled)noexcept{analyzer_.configureStopped(enabled);analyzer_.setLatencyAudio(latency());}
 bool pollAnalyzer(AnalyzerPacket& packet)noexcept{return analyzer_.poll(packet);}
 bool pollTelemetry(EQTelemetry& result)noexcept{return pollLatest(telemetry_,result);}
 bool process(float* l,float* r,std::size_t n,const float* el=nullptr,const float* er=nullptr)noexcept{return processImpl(l,r,n,el,er,0,0,0);}
 // The host guarantees that compensation for acknowledgedLatency is effective
 // on this exact nonempty callback. Distinct timebases are not crossfaded by
 // the plugin: the host owns any transport-level continuity/muting strategy.
 // Invalid/premature/stale acknowledgement rejects before writing samples.
 bool processHostBoundary(float* l,float* r,std::size_t n,std::uint32_t token,std::size_t acknowledgedLatency,const float* el=nullptr,const float* er=nullptr)noexcept {
  return processScheduled(l,r,n,token,0,acknowledgedLatency,el,er);
 }
 // An equal-latency full-state transition starts its existing crossfade at
 // the exact offset. A different latency is accepted only at offset zero.
 bool processScheduled(float* l,float* r,std::size_t n,std::uint32_t token,std::size_t offset,std::size_t acknowledgedLatency,const float* el=nullptr,const float* er=nullptr)noexcept {
  return token&&processImpl(l,r,n,el,er,token,offset,acknowledgedLatency);
 }
private:
 bool processImpl(float* l,float* r,std::size_t n,const float* el,const float* er,std::uint32_t token,std::size_t eventOffset,std::size_t acknowledgedLatency)noexcept {
  if(!l||!r||l==r||((el==nullptr)!=(er==nullptr)))return false;
  if(!n)return !token;
  beginNext();
  const bool cancelled=next_&&next_->token&&!triggered_&&cancelToken_.load(std::memory_order_acquire)==next_->token;
  bool scheduled=false;
  if(token){
   if(!next_||next_->token!=token||triggered_||warm_||!ready(token)||cancelled||eventOffset>=n||acknowledgedLatency!=next_->latency)return false;
   if(next_->latency!=active_->latency){if(!negotiated_||eventOffset)return false;installNext();}
   else{scheduled=true;startedToken_.store(token,std::memory_order_release);readyToken_.store(0,std::memory_order_release);}
  }else if(cancelled)retireCancelled();
  analyzer_.setLatencyAudio(latency());
  EQTelemetry latest{};float inPeak=0,outPeak=0;
  for(std::size_t offset=0;offset<n;){
   if(scheduled&&offset==eventOffset){triggered_=true;scheduled=false;}
   auto count=std::min(chunkSize,n-offset);if(scheduled)count=std::min(count,eventOffset-offset);
   if(next_){if(warm_)count=std::min(count,warm_);else if(!next_->token||triggered_)count=std::min(count,fade_);}
   std::copy_n(l+offset,count,oldL_.data());std::copy_n(r+offset,count,oldR_.data());
   if(next_){std::copy_n(oldL_.data(),count,newL_.data());std::copy_n(oldR_.data(),count,newR_.data());}
   const auto* extL=el?el+offset:nullptr;const auto* extR=er?er+offset:nullptr;
   active_->engine->setFilterTap(filterTap_.data());analyzer_.setFilterLatency(active_->engine->filterLatency());
   if(!active_->process(oldL_.data(),oldR_.data(),count,extL,extR,latest))return false;
   EQTelemetry newTelemetry{};
   if(next_&&!next_->process(newL_.data(),newR_.data(),count,extL,extR,newTelemetry))return false;
   for(std::size_t i=0;i<count;++i){const auto j=offset+i;const float a=safe(l[j]),b=safe(r[j]);
    inPeak=std::max(inPeak,std::max(std::abs(a),std::abs(b)));
    float x=oldL_[i],y=oldR_[i];if(next_&&!warm_&&(!next_->token||triggered_)){const double mix=static_cast<double>(fadeSamples_-fade_+i+1)/fadeSamples_;x=static_cast<float>(x+(newL_[i]-x)*mix);y=static_cast<float>(y+(newR_[i]-y)*mix);}
    const float externalSampleL=el?safe(el[j]):0.f,externalSampleR=er?safe(er[j]):0.f;
    l[j]=safe(x);r[j]=safe(y);outPeak=std::max(outPeak,std::max(std::abs(l[j]),std::abs(r[j])));
    analyzer_.push(a,b,l[j],r[j],externalSampleL,externalSampleR,el!=nullptr,filterTap_[i]);
   }
   if(next_){if(warm_){warm_-=count;if(!warm_&&next_->token)readyToken_.store(next_->token,std::memory_order_release);}
    else if(!next_->token||triggered_){fade_-=count;if(!fade_){latest=newTelemetry;installNext();}}}
   offset+=count;
  }
  latest.block=++block_;latest.latencySamples=latency();latest.inputPeak=inPeak;latest.outputPeak=outPeak;latest.appliedTransactions=applied_;telemetry_.tryPush(latest);return true;
 }
};
}


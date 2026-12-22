#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <PhaseProcessing/PhaseProcessing.h>
#include <SpectralDynamics/SpectralDynamics.h>
#include <CharacterProcessing/CharacterProcessing.h>
#include <LookaheadBuffer/LookaheadBuffer.h>
#include <ParameterRegistry/SpscQueue.h>
#include <memory>
#include <vector>
#include <optional>
#include <array>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <utility>

namespace synthyboy::plugin {
// Latest completed STFT frame. Each logarithmic interval retains the signed
// gain of the strongest correction on either channel, after density smoothing.
struct SpectralGainSnapshot {
 static constexpr std::size_t columns=96;
 static double edgeHz(std::size_t i)noexcept{return 20.*std::pow(1000.,double(i)/columns);}
 std::array<float,columns> gainDb{};
 std::size_t fftSize=0; // zero until a frame is available
};
struct AdvancedConfig {
 // 0 selects the existing IIR bank. Odd nonzero taps select the stopped linear-phase design.
 std::size_t linearPhaseTaps=0;
 std::size_t spectralFFT=0; // 0 disables spectral processing
 dsp::SpectralConfig spectral{};
 dsp::CharacterMode character=dsp::CharacterMode::Clean;
 unsigned oversampling=1;
 std::size_t naturalPhaseTaps=0; // causal analog-magnitude approximation, mutually exclusive with linear phase
};
// Owns all advanced serial stages and delay alignment. Configuration requires both endpoints stopped.
class SignalChain {
public:
 struct PhaseBank {
  std::array<dsp::LinearPhaseFIR,2> linear{};
  std::array<dsp::MinimumPhaseFIR,2> natural{};
  bool isLinear=false;
 };
private:
 bool linear_=false,natural_=false;
 std::size_t linearTaps_=0,naturalTaps_=0,fadeSamples_=0;
 std::unique_ptr<PhaseBank> activeOwner_{},pendingOwner_{};
 PhaseBank* activePhase_=nullptr,*nextPhase_=nullptr;
 std::size_t phaseWarm_=0,phaseFade_=0;
 SpscQueue<PhaseBank*,1> phaseSubmissions_{},phaseRetired_{};
 std::array<std::optional<dsp::SpectralDynamics>,2> spectral_{};
 SpectralGainSnapshot gains_{};
 std::array<std::size_t,SpectralGainSnapshot::columns+1> edges_{};
 std::uint64_t capturedFrame_=0;
 std::array<dsp::CharacterProcessing,2> character_{};std::size_t characterLatency_=0;
 dsp::LookaheadBuffer dryL_{0},dryR_{0},preL_{0},preR_{0},extL_{0},extR_{0},extValid_{0},monL_{0},monR_{0};

 static void processBank(PhaseBank* b,double& l,double& r)noexcept{
  if(b->isLinear){l=b->linear[0].process(l);r=b->linear[1].process(r);}
  else{l=b->natural[0].process(l);r=b->natural[1].process(r);}
 }
public:
 SignalChain()=default;
 SignalChain(SignalChain&& o)noexcept
  :linear_(o.linear_),natural_(o.natural_),linearTaps_(o.linearTaps_),naturalTaps_(o.naturalTaps_),fadeSamples_(o.fadeSamples_),
   activeOwner_(std::move(o.activeOwner_)),pendingOwner_(std::move(o.pendingOwner_)),
   activePhase_(o.activePhase_),nextPhase_(o.nextPhase_),phaseWarm_(o.phaseWarm_),phaseFade_(o.phaseFade_),
   spectral_(std::move(o.spectral_)),gains_(o.gains_),edges_(o.edges_),capturedFrame_(o.capturedFrame_),
   character_(std::move(o.character_)),characterLatency_(o.characterLatency_),
   dryL_(std::move(o.dryL_)),dryR_(std::move(o.dryR_)),preL_(std::move(o.preL_)),preR_(std::move(o.preR_)),
   extL_(std::move(o.extL_)),extR_(std::move(o.extR_)),extValid_(std::move(o.extValid_)),
   monL_(std::move(o.monL_)),monR_(std::move(o.monR_)){
  o.linear_=false;o.natural_=false;o.activePhase_=nullptr;o.nextPhase_=nullptr;o.phaseWarm_=0;o.phaseFade_=0;
 }
 SignalChain& operator=(SignalChain&& o)noexcept{
  if(this==&o)return *this;
  PhaseBank* tmp=nullptr;
  while(phaseSubmissions_.tryPop(tmp)){}
  while(phaseRetired_.tryPop(tmp)){}
  linear_=o.linear_;natural_=o.natural_;linearTaps_=o.linearTaps_;naturalTaps_=o.naturalTaps_;fadeSamples_=o.fadeSamples_;
  activeOwner_=std::move(o.activeOwner_);pendingOwner_=std::move(o.pendingOwner_);
  activePhase_=o.activePhase_;nextPhase_=o.nextPhase_;phaseWarm_=o.phaseWarm_;phaseFade_=o.phaseFade_;
  spectral_=std::move(o.spectral_);gains_=o.gains_;edges_=o.edges_;capturedFrame_=o.capturedFrame_;
  character_=std::move(o.character_);characterLatency_=o.characterLatency_;
  dryL_=std::move(o.dryL_);dryR_=std::move(o.dryR_);preL_=std::move(o.preL_);preR_=std::move(o.preR_);
  extL_=std::move(o.extL_);extR_=std::move(o.extR_);extValid_=std::move(o.extValid_);
  monL_=std::move(o.monL_);monR_=std::move(o.monR_);
  o.linear_=false;o.natural_=false;o.activePhase_=nullptr;o.nextPhase_=nullptr;o.phaseWarm_=0;o.phaseFade_=0;
  return *this;
 }
 bool configure(double fs,const dsp::ParametricEQ& eq,const AdvancedConfig& c) {
  if(!std::isfinite(fs)||fs<8000||fs>768000||eq.sampleRate()!=fs)return false;
  if(eq.linearDesignOnly()&&!c.linearPhaseTaps)return false;
  if(c.naturalPhaseTaps>4095||(c.naturalPhaseTaps&&c.linearPhaseTaps))return false;
  if(c.linearPhaseTaps>4095||(c.linearPhaseTaps&&!(c.linearPhaseTaps&1)))return false;
  if(!dsp::SpectralDynamics::validConfig(c.spectral))return false;
  if(c.spectralFFT&&(c.spectralFFT<16||c.spectralFFT>8192||(c.spectralFFT&(c.spectralFFT-1))))return false;
  SignalChain next;
  next.fadeSamples_=std::max<std::size_t>(1,static_cast<std::size_t>(std::llround(fs*0.005)));
  if(c.linearPhaseTaps){
   // Only a diagonal stereo-common response is supported in this first integration.
   for(std::size_t i=0;i<dsp::ParametricEQ::capacity;++i){auto b=eq.config(i);if(b&&b->enabled&&(b->placement!=dsp::Placement::Stereo||b->type==dsp::FilterType::AllPass))return false;}
   std::size_t n=2048;while(n<=c.linearPhaseTaps*4)n*=2;
   std::vector<double> mag(n/2+1);for(std::size_t i=0;i<mag.size();++i)mag[i]=std::abs(eq.response(fs*i/n).ll);
   next.activeOwner_=std::make_unique<PhaseBank>();
   next.activeOwner_->isLinear=true;
   for(auto& f:next.activeOwner_->linear)if(!f.configure(mag,c.linearPhaseTaps))return false;
   next.linear_=true;next.linearTaps_=c.linearPhaseTaps;next.activePhase_=next.activeOwner_.get();
  }
  if(c.naturalPhaseTaps){
   std::size_t n=2048;while(n<=c.naturalPhaseTaps*4)n*=2;
   std::vector<double> mag(n/2+1);
   for(std::size_t i=0;i<mag.size();++i){auto m=eq.analogMagnitude(fs*i/n);if(!m)return false;mag[i]=*m;}
   next.activeOwner_=std::make_unique<PhaseBank>();
   next.activeOwner_->isLinear=false;
   for(auto& f:next.activeOwner_->natural)if(!f.configure(mag,c.naturalPhaseTaps))return false;
   next.natural_=true;next.naturalTaps_=c.naturalPhaseTaps;next.activePhase_=next.activeOwner_.get();
  }
  if(c.spectralFFT){
   for(auto& f:next.spectral_){f.emplace(c.spectralFFT,fs);if(!f->configure(c.spectral))return false;}
   // Prepare the bin bounds off the audio thread. Include 20 kHz in the last interval.
   for(std::size_t i=0;i<next.edges_.size();++i){
    const auto bin=SpectralGainSnapshot::edgeHz(i)*c.spectralFFT/fs;
    const auto end=i==SpectralGainSnapshot::columns?std::floor(bin)+1:std::ceil(bin);
    next.edges_[i]=std::min(c.spectralFFT/2+1,static_cast<std::size_t>(end));
   }
  }
  for(auto& f:next.character_)if(!f.configure(c.character,c.oversampling))return false;
  next.characterLatency_=next.character_[0].latency();const auto p=next.phaseLatency();const auto d=p+next.spectralLatency()+next.characterLatency_;
  next.dryL_=dsp::LookaheadBuffer(d);next.dryR_=dsp::LookaheadBuffer(d);
  next.preL_=dsp::LookaheadBuffer(p);next.preR_=dsp::LookaheadBuffer(p);next.extL_=dsp::LookaheadBuffer(p);next.extR_=dsp::LookaheadBuffer(p);next.extValid_=dsp::LookaheadBuffer(p);
  next.monL_=dsp::LookaheadBuffer(next.spectralLatency()+next.characterLatency_);next.monR_=dsp::LookaheadBuffer(next.spectralLatency()+next.characterLatency_);
  *this=std::move(next);return true;
 }
 std::optional<dsp::SpectralDynamics::PreparedConfig> prepareSpectral(dsp::SpectralConfig c)const noexcept{return spectral_[0]?spectral_[0]->prepareConfig(c):std::nullopt;}
 bool acceptsSpectral(const dsp::SpectralDynamics::PreparedConfig& p)const noexcept{return spectral_[0]&&spectral_[1]&&spectral_[0]->accepts(p)&&spectral_[1]->accepts(p);}
 bool scheduleSpectral(const dsp::SpectralDynamics::PreparedConfig& p)noexcept{return acceptsSpectral(p)&&spectral_[0]->schedule(p)&&spectral_[1]->schedule(p);}
 bool acceptsCharacter(dsp::CharacterMode m)const noexcept{return dsp::CharacterProcessing::validMode(m)&&character_[0].latencyFor(m)==characterLatency_;}
 bool setCharacter(dsp::CharacterMode m)noexcept{return acceptsCharacter(m)&&character_[0].setModeSameLatency(m)&&character_[1].setModeSameLatency(m);}
 bool linearPhase()const noexcept{return linear_;}
 bool naturalPhase()const noexcept{return natural_;}
 bool phaseDesigned()const noexcept{return linear_||natural_;}
 std::size_t phaseLatency()const noexcept{return linear_&&activePhase_?activePhase_->linear[0].latency():0;}
 void reclaimPhase()noexcept{
  PhaseBank* retired=nullptr;
  while(phaseRetired_.tryPop(retired)){
   if(retired==activeOwner_.get()){activeOwner_=std::move(pendingOwner_);}
   else if(retired==pendingOwner_.get()){pendingOwner_.reset();}
  }
 }
 bool phaseBusy()noexcept{reclaimPhase();return static_cast<bool>(pendingOwner_);}
 std::unique_ptr<PhaseBank> preparePhase(double fs,const dsp::ParametricEQ& eq)const{
  if(!phaseDesigned()||!std::isfinite(fs)||fs<8000||fs>768000||eq.sampleRate()!=fs)return {};
  if(linear_){
   for(std::size_t i=0;i<dsp::ParametricEQ::capacity;++i){auto b=eq.config(i);if(b&&b->enabled&&(b->placement!=dsp::Placement::Stereo||b->type==dsp::FilterType::AllPass))return {};}
   std::size_t n=2048;while(n<=linearTaps_*4)n*=2;
   std::vector<double> mag(n/2+1);for(std::size_t i=0;i<mag.size();++i)mag[i]=std::abs(eq.response(fs*i/n).ll);
   auto bank=std::make_unique<PhaseBank>();bank->isLinear=true;
   for(auto& f:bank->linear)if(!f.configure(mag,linearTaps_))return {};
   return bank;
  }
  if(natural_){
   std::size_t n=2048;while(n<=naturalTaps_*4)n*=2;
   std::vector<double> mag(n/2+1);
   for(std::size_t i=0;i<mag.size();++i){auto m=eq.analogMagnitude(fs*i/n);if(!m)return {};mag[i]=*m;}
   auto bank=std::make_unique<PhaseBank>();bank->isLinear=false;
   for(auto& f:bank->natural)if(!f.configure(mag,naturalTaps_))return {};
   return bank;
  }
  return {};
 }
 bool submitPhase(std::unique_ptr<PhaseBank> bank)noexcept{
  reclaimPhase();
  if(!bank||pendingOwner_||!phaseDesigned())return false;
  PhaseBank* raw=bank.get();
  pendingOwner_=std::move(bank);
  if(!phaseSubmissions_.tryPush(raw)){pendingOwner_.reset();return false;}
  return true;
 }
 std::size_t spectralLatency()const noexcept{return spectral_[0]?spectral_[0]->latency():0;}
 std::size_t latency()const noexcept{return dryL_.latency();}
 // Audio owner only. Scan at most one pair of gain arrays per block, and
 // only after a new hop. The consumer sees a value copy via EQTelemetry.
 const SpectralGainSnapshot& spectralGains()noexcept{
  if(!spectral_[0]||capturedFrame_==spectral_[0]->completedFrames())return gains_;
  capturedFrame_=spectral_[0]->completedFrames();
  const auto& left=spectral_[0]->gainDb();
  const auto& right=spectral_[1]->gainDb();
  for(std::size_t i=0;i<gains_.columns;++i){
   double peak=0;
   for(std::size_t k=edges_[i];k<edges_[i+1];++k){
    if(std::abs(left[k])>std::abs(peak))peak=left[k];
    if(std::abs(right[k])>std::abs(peak))peak=right[k];
   }
   gains_.gainDb[i]=static_cast<float>(peak);
  }
  gains_.fftSize=spectralLatency();
  return gains_;
 }
 void reset()noexcept{
  capturedFrame_=0;gains_={};
  if(nextPhase_){PhaseBank* old=activePhase_;activePhase_=nextPhase_;nextPhase_=nullptr;if(old)phaseRetired_.tryPush(old);}
  PhaseBank* queued=nullptr;
  while(phaseSubmissions_.tryPop(queued)){PhaseBank* old=activePhase_;activePhase_=queued;if(old)phaseRetired_.tryPush(old);}
  phaseWarm_=0;phaseFade_=0;
  if(activePhase_){for(auto& f:activePhase_->linear)f.reset();for(auto& f:activePhase_->natural)f.reset();}
  for(auto& f:spectral_)if(f)f->reset();for(auto& f:character_)f.reset();
  dryL_.reset();dryR_.reset();preL_.reset();preR_.reset();extL_.reset();extR_.reset();extValid_.reset();monL_.reset();monR_.reset();
 }
 bool staticEQ(dsp::ParametricEQ& eq,double& l,double& r)noexcept{
  if(!phaseDesigned())return eq.process(l,r);
  if(!nextPhase_&&phaseSubmissions_.tryPop(nextPhase_)){
   phaseWarm_=nextPhase_->isLinear?linearTaps_:naturalTaps_;
   phaseFade_=fadeSamples_;
  }
  if(nextPhase_){
   if(phaseWarm_>0){
    double nl=l,nr=r;
    processBank(activePhase_,l,r);
    processBank(nextPhase_,nl,nr);
    --phaseWarm_;
   }else if(phaseFade_>0){
    double nl=l,nr=r;
    processBank(activePhase_,l,r);
    processBank(nextPhase_,nl,nr);
    const double mix=static_cast<double>(fadeSamples_-phaseFade_+1)/static_cast<double>(fadeSamples_);
    l=l*(1.0-mix)+nl*mix;
    r=r*(1.0-mix)+nr*mix;
    --phaseFade_;
    if(phaseFade_==0){
     PhaseBank* old=activePhase_;
     activePhase_=nextPhase_;
     nextPhase_=nullptr;
     if(old)phaseRetired_.tryPush(old);
    }
   }else{
    processBank(activePhase_,l,r);
   }
  }else{
   processBank(activePhase_,l,r);
  }
  return true;
 }
 bool alignDetector(double& l,double& r,double& el,double& er)noexcept{const bool valid=std::isfinite(el)&&std::isfinite(er);l=preL_.process(l);r=preR_.process(r);el=extL_.process(valid?el:0);er=extR_.process(valid?er:0);return extValid_.process(valid?1.:0.)>.5;}
 void advanced(double& l,double& r,const double* sideL=nullptr,const double* sideR=nullptr)noexcept{if(spectral_[0]){dsp::SpectralDynamics::processStereo(*spectral_[0],*spectral_[1],l,r,sideL,sideR);}l=character_[0].process(l);r=character_[1].process(r);}
 void alignDry(double& l,double& r)noexcept{l=dryL_.process(l);r=dryR_.process(r);}
 void alignMonitor(double& l,double& r)noexcept{l=monL_.process(l);r=monR_.process(r);}
};
}

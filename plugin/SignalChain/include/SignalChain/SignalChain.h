#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <PhaseProcessing/PhaseProcessing.h>
#include <SpectralDynamics/SpectralDynamics.h>
#include <CharacterProcessing/CharacterProcessing.h>
#include <LookaheadBuffer/LookaheadBuffer.h>
#include <ParameterRegistry/SpscQueue.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>
#include <limits>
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
 static double edgeHz(double i)noexcept{return 20.*std::pow(1000.,i/columns);}
 std::array<float,columns> gainDb{};
 std::size_t fftSize=0; // zero until a frame is available
};
struct AdvancedConfig {
 // 0 selects the existing IIR bank. Odd nonzero taps (up to 16383) select linear phase with taps/2 samples of delay.
 std::size_t linearPhaseTaps=0;
 std::size_t spectralFFT=0; // 0 disables spectral processing
 dsp::SpectralConfig spectral{};
 dsp::CharacterMode character=dsp::CharacterMode::Clean;
 unsigned oversampling=1;
 // Natural Phase: the matched IIR sections with a correction FIR of this many taps (33 to 255) towards the analog
 // prototype. Mutually exclusive with linear phase.
 std::size_t naturalPhaseTaps=0;
};
// Owns all advanced serial stages and delay alignment. Configuration requires both endpoints stopped.
class SignalChain {
public:
 static constexpr std::size_t naturalMinTaps=33,naturalMaxTaps=255,naturalMaxDelay=64;
 static constexpr std::size_t naturalDelay(std::size_t taps)noexcept{return taps/2<naturalMaxDelay?taps/2:naturalMaxDelay;}
 // One designed phase stage for every band, immutable once built: IIR sections and one FIR stage. Bands on one
 // stereo basis need two filters: L and R, or M and S. Bands on both bases need the full 2x2 matrix (LL, LR, RL, RR) in
 // the same stage, so mixed routing adds no second latency.
 // Linear phase: the FIR carries the magnitudes. All-pass bands have no magnitude to design, so they are IIR behind it; only
 // a one-sided all-pass among bands of the other basis changes levels by its position and is part of the matrix.
 // Natural Phase: every band is an IIR section and the FIR behind them is the delayed ratio of the analog to the digital
 // response.
 struct PhaseBank {
  std::array<dsp::FIRKernel,4> fir{};
  dsp::FIRBasis basis=dsp::FIRBasis::LeftRight;
  dsp::ParametricEQ::PreparedBank iir{};
  std::size_t iirCount=0,latency=0;
  double sampleRate=48000,scale=dsp::eq_parameters::scaleDefault;
  bool symmetric=false;   // the filters are linear-phase designs
  std::uint64_t serial=0;   // tells one design from the next, never reused
  dsp::FIRFilter filter()const noexcept{
   dsp::FIRFilter f{basis,{}};
   for(std::size_t i=0;i<fir.size();++i)if(!fir[i].coefficients().empty())f.kernel[i]=&fir[i];
   return f;
  }
  // Control thread, allocates. The response of the finished stage (IIR and FIR) at `count` frequencies in Hz, without
  // the delay of `latency` samples: four bins of a transform per filter around each of them, so a whole graph costs little more
  // than one point.
  void response(const double* hz,std::size_t count,dsp::ParametricEQ::Response* out)const{
   using H=std::complex<double>;using Response=dsp::ParametricEQ::Response;
   constexpr std::size_t n=65536;
   // The four nearest bins of every frequency. Past both ends the spectrum of a real filter mirrors.
   std::vector<std::size_t> bins(4*count);std::vector<bool> mirrored(4*count);std::vector<std::array<double,4>> weight(count);
   for(std::size_t j=0;j<count;++j){
    const double x=std::clamp(hz[j],0.,sampleRate*.5)/sampleRate*double(n);
    const std::size_t i=std::min(static_cast<std::size_t>(x),n/2-1);const double t=x-double(i);
    weight[j]={-t*(t-1)*(t-2)/6,(t+1)*(t-1)*(t-2)/2,-(t+1)*t*(t-2)/2,(t+1)*t*(t-1)/6};   // a cubic through them
    for(std::size_t k=0;k<4;++k){
     mirrored[4*j+k]=i+k==0||i+k>n/2+1;
     bins[4*j+k]=i+k==0?1:i+k>n/2+1?n+1-i-k:i+k-1;
    }
   }
   std::array<std::vector<H>,4> value;
   for(std::size_t path=0;path<fir.size();++path){
    const auto& h=fir[path].coefficients();if(h.empty())continue;
    auto& v=value[path];v.resize(bins.size());dsp::SplitTransform(n,h.size()).forward(h.data(),h.size(),bins,v.data());
    for(std::size_t i=0;i<v.size();++i){v[i]*=std::polar(1.,2*dsp::pi*double(bins[i]*latency%n)/double(n));if(mirrored[i])v[i]=std::conj(v[i]);}
   }
   for(std::size_t j=0;j<count;++j){
    const double f=std::clamp(hz[j],0.,sampleRate*.5);
    std::array<H,4> v{};
    for(std::size_t path=0;path<v.size();++path)if(!value[path].empty())for(std::size_t k=0;k<4;++k)v[path]+=weight[j][k]*value[path][4*j+k];
    Response sections;
    for(const auto& plan:iir)if(const auto h=dsp::ParametricEQ::preparedResponse(plan,f);h!=H{1.})sections=dsp::ParametricEQ::cascadeResponse(sections,h,plan.placement());
    Response stage{v[0],0,0,v[1]};
    if(basis==dsp::FIRBasis::MidSide)stage={(v[0]+v[1])*.5,(v[0]-v[1])*.5,(v[0]-v[1])*.5,(v[0]+v[1])*.5};
    else if(basis==dsp::FIRBasis::Matrix)stage={v[0],v[1],v[2],v[3]};
    out[j]={stage.ll*sections.ll+stage.lr*sections.rl,stage.ll*sections.lr+stage.lr*sections.rr,
            stage.rl*sections.ll+stage.rr*sections.rl,stage.rl*sections.lr+stage.rr*sections.rr};
   }
  }
 };
private:
 bool linear_=false,natural_=false;
 std::size_t phaseTaps_=0,fadeSamples_=0;
 std::unique_ptr<PhaseBank> activeOwner_{},pendingOwner_{};
 PhaseBank* activePhase_=nullptr,*nextPhase_=nullptr;
 std::unique_ptr<dsp::PartitionedConvolver> convolver_{};
 std::unique_ptr<dsp::ParametricEQ> sections_{};   // the running IIR part of the phase stage
 bool sectionsPending_=false;
 // The sections of a new bank change one after the other, at most maxFades at a time: the next slot, or capacity when none waits.
 static constexpr std::size_t maxFades=4,noSection=dsp::ParametricEQ::capacity;
 std::size_t nextSection_=noSection;
 void continueSections()noexcept{
  std::size_t fades=0;for(std::size_t i=0;i<nextSection_;++i)fades+=sections_->transitioning(i);
  for(;nextSection_<noSection&&fades<maxFades&&room(fadeSamples_);++nextSection_){sections_->installStaged(nextSection_,fadeSamples_);fades+=sections_->transitioning(nextSection_);}
 }
 bool sectionsChanging()const noexcept{
  if(sectionsPending_||nextSection_<noSection)return true;
  for(std::size_t i=0;i<noSection;++i)if(sections_->transitioning(i))return true;
  return false;
 }
 SpscQueue<PhaseBank*,1> phaseSubmissions_{},phaseRetired_{};
 std::array<std::optional<dsp::SpectralDynamics>,2> spectral_{};
 SpectralGainSnapshot gains_{};
 std::array<std::array<std::uint32_t,2>,SpectralGainSnapshot::columns> spans_{};   // first bin and the bin after the last of every column
 std::uint64_t capturedFrame_=0;
 std::array<dsp::CharacterProcessing,2> character_{};std::size_t characterLatency_=0;
 dsp::LookaheadBuffer dryL_{0},dryR_{0},preL_{0},preR_{0},extL_{0},extR_{0},extValid_{0},monL_{0},monR_{0};

 // Work that starts now and lasts `samples` is over before the next spectral frame, and none falls into this block or fell into the one
 // before. A frame of a long transform takes about a third of a short callback and a part of the next one, so changes of the other stages
 // wait for it to pass. Set once per block.
 std::size_t block_=0,untilFrame_=0;
 static constexpr std::size_t heavyHop=2048;

 using Spectrum=std::vector<std::complex<double>>;
 static bool midSidePlacement(dsp::Placement p)noexcept{return p==dsp::Placement::Mid||p==dsp::Placement::Side;}
 static constexpr std::array<std::complex<double> dsp::ParametricEQ::Response::*,4> entries{
  &dsp::ParametricEQ::Response::ll,&dsp::ParametricEQ::Response::lr,&dsp::ParametricEQ::Response::rl,&dsp::ParametricEQ::Response::rr};
 static bool designLinear(double fs,const dsp::ParametricEQ& eq,std::size_t taps,PhaseBank& bank,const std::function<void()>& between){
  using dsp::Placement;
  // The longest grid of the FFT class, whatever the length.
  constexpr std::size_t n=65536,bins=n/2+1;
  const std::size_t delay=taps/2;
  bool leftRight=false,midSide=false,ordered=false;
  for(std::size_t slot=0;slot<dsp::ParametricEQ::capacity;++slot){
   const auto b=eq.config(slot);if(!b||!b->enabled||b->placement==Placement::Stereo)continue;
   (midSidePlacement(b->placement)?midSide:leftRight)=true;ordered=ordered||b->type==dsp::FilterType::AllPass;
  }
  const bool matrix=leftRight&&midSide;ordered=ordered&&matrix;
  bank.symmetric=!ordered;bank.basis=matrix?dsp::FIRBasis::Matrix:midSide?dsp::FIRBasis::MidSide:dsp::FIRBasis::LeftRight;
  // An all-pass has no magnitude. Unless its place among the bands counts, it runs as a section.
  const auto section=[&](const dsp::BandConfig& b){return b.type==dsp::FilterType::AllPass&&!(ordered&&b.placement!=Placement::Stereo);};
  for(std::size_t slot=0;slot<dsp::ParametricEQ::capacity;++slot){
   const auto b=eq.config(slot);if(!b||!b->enabled||!section(*b))continue;
   if(!dsp::ParametricEQ::prepareBand(fs,*b,bank.iir[slot],eq.gainScale()))return false;
   ++bank.iirCount;
  }
  // The targets of the filters, the only arrays of the length of the grid: audio runs meanwhile and shares the cache. Everything
  // between them and the bands is worked out for a few hundred bins at a time.
  std::array<std::vector<float>,4> real,imaginary;
  for(std::size_t path=0;path<(matrix?4u:2u);++path){real[path].resize(bins);if(ordered)imaginary[path].resize(bins);}
  constexpr std::size_t block=256;
  // Neighbouring bands of one basis commute and share a run of two component magnitudes. Stereo bands commute with everything.
  struct Run {bool midSide=false;std::array<std::array<double,block>,2> magnitude{};std::array<std::array<std::complex<double>,block>,2> phase{};};
  struct Scratch {std::array<double,block> common{};Run run{};std::array<dsp::ParametricEQ::Response,block> product{};};
  const auto scratch=std::make_unique<Scratch>();auto& common=scratch->common;auto& run=scratch->run;auto& product=scratch->product;
  for(std::size_t first=0;first<bins;first+=block){
   if(between)between();
   const std::size_t count=std::min(block,bins-first);
   common.fill(1.);if(matrix)product.fill({});
   const auto open=[&](bool ms){run.midSide=ms;for(auto& m:run.magnitude)m.fill(1.);if(ordered)for(auto& p:run.phase)p.fill(1.);};
   const auto close=[&]{
    for(std::size_t side=0;side<2;++side){
     const auto placement=run.midSide?(side?Placement::Side:Placement::Mid):(side?Placement::Right:Placement::Left);
     for(std::size_t i=0;i<count;++i)product[i]=dsp::ParametricEQ::cascadeResponse(product[i],ordered?run.magnitude[side][i]*run.phase[side][i]:run.magnitude[side][i],placement);
    }
   };
   open(midSide);
   for(std::size_t slot=0;slot<dsp::ParametricEQ::capacity;++slot){
    const auto b=eq.config(slot);if(!b||!b->enabled||section(*b))continue;
    auto* target=&common;
    if(b->placement!=Placement::Stereo){
     const bool ms=midSidePlacement(b->placement);
     if(run.midSide!=ms){close();open(ms);}
     const std::size_t side=b->placement==Placement::Right||b->placement==Placement::Side;
     if(b->type==dsp::FilterType::AllPass){
      const auto c=dsp::allPass(fs,b->frequency,b->q);if(!c)return false;
      for(std::size_t i=0;i<count;++i)run.phase[side][i]*=c->response(2*dsp::pi*double(first+i)/double(n));
      continue;
     }
     target=&run.magnitude[side];
    }
    for(std::size_t i=0;i<count;++i){const auto m=eq.targetMagnitude(slot,fs*double(first+i)/double(n));if(!m)return false;(*target)[i]*=*m;}
   }
   if(matrix)close();
   for(std::size_t path=0;path<(matrix?4u:2u);++path)for(std::size_t i=0;i<count;++i){
    const std::complex<double> v=common[i]*(matrix?product[i].*entries[path]:run.magnitude[path][i]);
    if(!(std::abs(v)<=double(std::numeric_limits<float>::max())))return false;
    real[path][first+i]=float(v.real());if(ordered)imaginary[path][first+i]=float(v.imag());
   }
  }
  for(std::size_t path=0;path<(matrix?4u:2u);++path){
   if(path==1&&!matrix&&real[1]==real[0]){bank.fir[1]=bank.fir[0];break;}
   if(between)between();
   const auto& a=real[path];const auto& b=imaginary[path];
   if(!bank.fir[path].replace(dsp::windowedImpulse([&](std::size_t k){return std::complex<double>{a[k],ordered?b[k]:0.f};},bins,taps,delay,!ordered)))return false;
  }
  return true;
 }
 static bool designNatural(double fs,const dsp::ParametricEQ& eq,std::size_t taps,PhaseBank& bank){
  using H=std::complex<double>;using Response=dsp::ParametricEQ::Response;
  constexpr std::size_t n=4096,bins=n/2+1;
  std::array<std::size_t,dsp::ParametricEQ::capacity> used{};std::size_t count=0;
  bool leftRight=false,midSide=false;
  for(std::size_t slot=0;slot<dsp::ParametricEQ::capacity;++slot){
   const auto b=eq.config(slot);if(!b)continue;
   if(!dsp::ParametricEQ::prepareBand(fs,*b,bank.iir[slot],eq.gainScale()))return false;
   if(!b->enabled)continue;
   used[count++]=slot;++bank.iirCount;
   if(b->placement!=dsp::Placement::Stereo)(midSidePlacement(b->placement)?midSide:leftRight)=true;
  }
  bank.basis=leftRight&&midSide?dsp::FIRBasis::Matrix:midSide?dsp::FIRBasis::MidSide:dsp::FIRBasis::LeftRight;
  const bool matrix=bank.basis==dsp::FIRBasis::Matrix;
  const std::size_t paths=matrix?4:2;
  std::array<Spectrum,4> target;for(std::size_t p=0;p<paths;++p)target[p].resize(bins);
  // Below -40 dB the correction fades out: it cannot be heard there, and a large ratio deep in a stop band would spill into
  // the pass band of so short a filter.
  const auto weighted=[](H correction,double level,H unity){return unity+(correction-unity)*std::min(1.,level*100);};
  for(std::size_t i=0;i<bins;++i){
   const double f=std::max(1.,fs*double(i)/double(n));
   // Above 0.45 fs the phase turns to 0, as a real filter needs at Nyquist.
   const double x=std::clamp((double(i)/double(n)-.45)/.05,0.,1.),keep=.5+.5*std::cos(dsp::pi*x);
   const auto real=[&](H v){const double sign=v.real()<0?-1.:1.;return sign*std::polar(std::abs(v),std::arg(sign*v)*keep);};
   Response analog,digital,ratios;std::array<H,2> side{1.,1.};std::array<double,2> level{1.,1.};
   for(std::size_t k=0;k<count;++k){
    const auto& plan=bank.iir[used[k]];
    H a=dsp::ParametricEQ::analogResponse(plan,f),d=dsp::ParametricEQ::preparedResponse(plan,f),q=a/d;
    if(!std::isfinite(std::norm(q))||std::norm(q)>256.){   // on an exact zero the limit is read next to it
     a=dsp::ParametricEQ::analogResponse(plan,f*1.00001);d=dsp::ParametricEQ::preparedResponse(plan,f*1.00001);q=a/d;
     if(!std::isfinite(std::norm(q))||std::norm(q)>256.){q=1.;d=a;}
    }
    const auto placement=plan.placement();
    if(matrix){
     analog=dsp::ParametricEQ::cascadeResponse(analog,a,placement);digital=dsp::ParametricEQ::cascadeResponse(digital,d,placement);
     ratios=dsp::ParametricEQ::cascadeResponse(ratios,q,placement);
    }else for(std::size_t c=0;c<2;++c){
     if(placement!=dsp::Placement::Stereo&&c!=std::size_t(placement==dsp::Placement::Right||placement==dsp::Placement::Side))continue;
     side[c]*=q;level[c]*=std::abs(a);
    }
   }
   if(!matrix){for(std::size_t c=0;c<2;++c)target[c][i]=real(weighted(side[c],level[c],1.));continue;}
   // analog * inverse(digital). Where the digital matrix is close to singular, the product of the band ratios stands in.
   const H det=digital.ll*digital.rr-digital.lr*digital.rl;
   Response c{(analog.ll*digital.rr-analog.lr*digital.rl)/det,(analog.lr*digital.ll-analog.ll*digital.lr)/det,
              (analog.rl*digital.rr-analog.rr*digital.rl)/det,(analog.rr*digital.ll-analog.rl*digital.lr)/det};
   for(const auto entry:entries)if(!std::isfinite(std::norm(c.*entry))||std::norm(c.*entry-ratios.*entry)>1.){c=ratios;break;}
   const double first=std::hypot(std::abs(analog.ll),std::abs(analog.lr)),second=std::hypot(std::abs(analog.rl),std::abs(analog.rr));
   for(std::size_t p=0;p<paths;++p)target[p][i]=real(weighted(c.*entries[p],p<2?first:second,p==0||p==3?1.:0.));
  }
  for(std::size_t p=0;p<paths;++p){
   if(p==1&&!matrix&&target[1]==target[0]){bank.fir[1]=bank.fir[0];continue;}
   if(!bank.fir[p].replace(dsp::windowedImpulse(target[p],taps,naturalDelay(taps))))return false;
  }
  return true;
 }
 // Control owner only. Empty when a band cannot be designed (for example a combined gain above the FIR limit).
 static std::unique_ptr<PhaseBank> designPhase(double fs,const dsp::ParametricEQ& eq,bool linear,std::size_t taps,const std::function<void()>& between={}){
  auto bank=std::make_unique<PhaseBank>();
  bank->sampleRate=fs;bank->scale=eq.gainScale();bank->latency=linear?taps/2:naturalDelay(taps);
  static std::atomic<std::uint64_t> serial{0};bank->serial=1+serial.fetch_add(1,std::memory_order_relaxed);
  bank->iir.fill(dsp::ParametricEQ::prepareRemoval(fs));
  if(!(linear?designLinear(fs,eq,taps,*bank,between):designNatural(fs,eq,taps,*bank)))return {};
  return bank;
 }
 void retire(PhaseBank* bank)noexcept{PhaseBank* old=activePhase_;activePhase_=bank;if(old)phaseRetired_.tryPush(old);}
public:
 SignalChain()=default;
 SignalChain(SignalChain&& o)noexcept
  :linear_(o.linear_),natural_(o.natural_),phaseTaps_(o.phaseTaps_),fadeSamples_(o.fadeSamples_),
   activeOwner_(std::move(o.activeOwner_)),pendingOwner_(std::move(o.pendingOwner_)),
   activePhase_(o.activePhase_),nextPhase_(o.nextPhase_),
   convolver_(std::move(o.convolver_)),sections_(std::move(o.sections_)),sectionsPending_(o.sectionsPending_),nextSection_(o.nextSection_),
   spectral_(std::move(o.spectral_)),gains_(o.gains_),spans_(o.spans_),capturedFrame_(o.capturedFrame_),
   character_(std::move(o.character_)),characterLatency_(o.characterLatency_),
   dryL_(std::move(o.dryL_)),dryR_(std::move(o.dryR_)),preL_(std::move(o.preL_)),preR_(std::move(o.preR_)),
   extL_(std::move(o.extL_)),extR_(std::move(o.extR_)),extValid_(std::move(o.extValid_)),
   monL_(std::move(o.monL_)),monR_(std::move(o.monR_)){
  o.linear_=false;o.natural_=false;o.activePhase_=nullptr;o.nextPhase_=nullptr;o.sectionsPending_=false;o.nextSection_=noSection;
 }
 SignalChain& operator=(SignalChain&& o)noexcept{
  if(this==&o)return *this;
  PhaseBank* tmp=nullptr;
  while(phaseSubmissions_.tryPop(tmp)){}
  while(phaseRetired_.tryPop(tmp)){}
  linear_=o.linear_;natural_=o.natural_;phaseTaps_=o.phaseTaps_;fadeSamples_=o.fadeSamples_;
  activeOwner_=std::move(o.activeOwner_);pendingOwner_=std::move(o.pendingOwner_);
  activePhase_=o.activePhase_;nextPhase_=o.nextPhase_;
  convolver_=std::move(o.convolver_);sections_=std::move(o.sections_);sectionsPending_=o.sectionsPending_;nextSection_=o.nextSection_;
  spectral_=std::move(o.spectral_);gains_=o.gains_;spans_=o.spans_;capturedFrame_=o.capturedFrame_;
  character_=std::move(o.character_);characterLatency_=o.characterLatency_;
  dryL_=std::move(o.dryL_);dryR_=std::move(o.dryR_);preL_=std::move(o.preL_);preR_=std::move(o.preR_);
  extL_=std::move(o.extL_);extR_=std::move(o.extR_);extValid_=std::move(o.extValid_);
  monL_=std::move(o.monL_);monR_=std::move(o.monR_);
  o.linear_=false;o.natural_=false;o.activePhase_=nullptr;o.nextPhase_=nullptr;o.sectionsPending_=false;o.nextSection_=noSection;
  return *this;
 }
 bool configure(double fs,const dsp::ParametricEQ& eq,const AdvancedConfig& c) {
  if(!std::isfinite(fs)||fs<8000||fs>768000||eq.sampleRate()!=fs)return false;
  if(eq.linearDesignOnly()&&!c.linearPhaseTaps)return false;
  if(c.naturalPhaseTaps&&(c.naturalPhaseTaps<naturalMinTaps||c.naturalPhaseTaps>naturalMaxTaps||c.linearPhaseTaps))return false;
  if(c.linearPhaseTaps>dsp::firMaxTaps||(c.linearPhaseTaps&&!(c.linearPhaseTaps&1)))return false;
  if(!dsp::SpectralDynamics::validConfig(c.spectral))return false;
  if(c.spectralFFT&&(c.spectralFFT<16||c.spectralFFT>8192||(c.spectralFFT&(c.spectralFFT-1))))return false;
  SignalChain next;
  next.fadeSamples_=std::max<std::size_t>(1,static_cast<std::size_t>(std::llround(fs*0.005)));
  if(c.linearPhaseTaps||c.naturalPhaseTaps){
   next.linear_=c.linearPhaseTaps!=0;next.natural_=!next.linear_;
   next.phaseTaps_=next.linear_?c.linearPhaseTaps:c.naturalPhaseTaps;
   next.activeOwner_=designPhase(fs,eq,next.linear_,next.phaseTaps_);
   if(!next.activeOwner_)return false;
   next.activePhase_=next.activeOwner_.get();
   next.sections_=std::make_unique<dsp::ParametricEQ>();
   if(!next.sections_->prepare(fs)||!next.sections_->applyPreparedBank(next.activePhase_->iir,0,next.activePhase_->scale))return false;
   next.convolver_=std::make_unique<dsp::PartitionedConvolver>();
   if(!next.convolver_->prepare(next.phaseTaps_)||!next.convolver_->set(next.activePhase_->filter()))return false;
  }
  if(c.spectralFFT){
   for(auto& f:next.spectral_){f.emplace(c.spectralFFT,fs);if(!f->configure(c.spectral))return false;}
   if(next.convolver_)next.convolver_->yieldEvery(next.spectral_[0]->hop());
   // Prepare the bin bounds off the audio thread. Include 20 kHz in the last interval.
   // A column narrower than a bin shows the bin it lies in.
   const auto bin=[&](double column){return SpectralGainSnapshot::edgeHz(column)*c.spectralFFT/fs;};
   const auto bins=c.spectralFFT/2+1;
   for(std::size_t i=0;i<next.spans_.size();++i){
    auto first=std::min(bins,static_cast<std::size_t>(std::ceil(bin(i))));
    auto end=std::min(bins,static_cast<std::size_t>(i+1==next.spans_.size()?std::floor(bin(i+1))+1:std::ceil(bin(i+1))));
    if(first>=end&&bin(i)<bins){first=std::min(bins-1,static_cast<std::size_t>(std::lround(bin(i+.5))));end=first+1;}
    next.spans_[i]={static_cast<std::uint32_t>(first),static_cast<std::uint32_t>(end)};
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
 std::size_t phaseLatency()const noexcept{return activePhase_?activePhase_->latency:0;}
 // Control owner only: the newest designed stage, for the graph. Valid until the next phase call on this thread.
 const PhaseBank* phaseBank()const noexcept{return pendingOwner_?pendingOwner_.get():activeOwner_.get();}
 void reclaimPhase()noexcept{
  PhaseBank* retired=nullptr;
  while(phaseRetired_.tryPop(retired)){
   if(retired==activeOwner_.get()){activeOwner_=std::move(pendingOwner_);}
   else if(retired==pendingOwner_.get()){pendingOwner_.reset();}
  }
 }
 bool phaseBusy()noexcept{reclaimPhase();return static_cast<bool>(pendingOwner_);}
 // `between` is called now and then: the design of a long linear-phase filter takes a tenth of a second and more on a slow device.
 std::unique_ptr<PhaseBank> preparePhase(double fs,const dsp::ParametricEQ& eq,const std::function<void()>& between={})const{
  if(!phaseDesigned()||!std::isfinite(fs)||fs<8000||fs>768000||eq.sampleRate()!=fs)return {};
  return designPhase(fs,eq,linear_,phaseTaps_,between);
 }
 bool submitPhase(std::unique_ptr<PhaseBank> bank)noexcept{
  reclaimPhase();
  if(!bank||pendingOwner_||!phaseDesigned())return false;
  PhaseBank* raw=bank.get();
  pendingOwner_=std::move(bank);
  if(!phaseSubmissions_.tryPush(raw)){pendingOwner_.reset();return false;}
  return true;
 }
 // Audio owner: a new phase stage waits for its exchange or has not finished it.
 bool phaseChanging()const noexcept{return nextPhase_||phaseSubmissions_.front();}
 std::size_t spectralLatency()const noexcept{return spectral_[0]?spectral_[0]->latency():0;}
 std::size_t latency()const noexcept{return dryL_.latency();}
 // Stages behind the monitor tap. The monitor path only aligns their delay, so its level can differ from the processed signal.
 bool processesAfterMonitor()const noexcept{return spectral_[0]||characterLatency_||character_[0].mode()!=dsp::CharacterMode::Clean;}
 std::size_t monitorLatency()const noexcept{return monL_.latency();}
 // Audio owner only. Scan at most one pair of gain arrays per block, and
 // only after a new hop. The consumer sees a value copy via EQTelemetry.
 const SpectralGainSnapshot& spectralGains()noexcept{
  if(!spectral_[0]||capturedFrame_==spectral_[0]->completedFrames())return gains_;
  capturedFrame_=spectral_[0]->completedFrames();
  const auto& left=spectral_[0]->gainDb();
  const auto& right=spectral_[1]->gainDb();
  for(std::size_t i=0;i<gains_.columns;++i){
   double peak=0;
   for(std::size_t k=spans_[i][0];k<spans_[i][1];++k){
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
  PhaseBank* next=nextPhase_;nextPhase_=nullptr;
  while(phaseSubmissions_.tryPop(next)){}
  if(sections_){
   sections_->reset();
   if(next){sections_->applyPreparedBank(next->iir,0,next->scale);retire(next);convolver_->set(activePhase_->filter());}
   sections_->reset();convolver_->reset();
  }
  sectionsPending_=false;nextSection_=noSection;
  for(auto& f:spectral_)if(f)f->reset();for(auto& f:character_)f.reset();
  dryL_.reset();dryR_.reset();preL_.reset();preR_.reset();extL_.reset();extR_.reset();extValid_.reset();monL_.reset();monR_.reset();
 }
 // Audio owner, before a block of n samples.
 void beginBlock(std::size_t n)noexcept{block_=n;untilFrame_=spectral_[0]?spectral_[0]->untilFrame():0;}
 // True as well when the frames are short, or so close to each other that such a gap never comes.
 bool room(std::size_t samples)const noexcept{
  if(!spectral_[0]||spectral_[0]->hop()<heavyHop)return true;
  const auto hop=spectral_[0]->hop(),slack=spectral_[0]->slack();
  return samples+3*block_+2*slack>hop||(untilFrame_>=samples+2*block_+slack&&untilFrame_+block_+slack<=hop);
 }
 // The static bands of a phase mode over n samples in place, or `eq` in Zero Latency.
 bool staticEQ(dsp::ParametricEQ& eq,double* l,double* r,std::size_t n)noexcept{
  if(!phaseDesigned()){for(std::size_t i=0;i<n;++i)if(!eq.process(l[i],r[i]))return false;return true;}
  // An exchange waits for a tail block, computes one with both filters and then ramps.
  if(!nextPhase_&&room(2*dsp::firTailBlock+fadeSamples_)&&phaseSubmissions_.tryPop(nextPhase_))sectionsPending_=convolver_->exchange(nextPhase_->filter(),fadeSamples_);
  while(n){
   // The sections start to change with the FIR. Compatible ones keep their state and glide. Until all have changed, the filter of
   // Natural Phase corrects the top octave for bands that are not there yet or not any more, which is a small difference.
   if(sectionsPending_&&convolver_->ramping()){if(sections_->stageBank(nextPhase_->iir,nextPhase_->scale))nextSection_=0;sectionsPending_=false;}
   if(nextSection_<noSection)continueSections();
   const std::size_t m=std::min({n,dsp::ParametricEQ::blockMax,sectionsPending_?convolver_->untilBoundary():n});
   // Natural Phase corrects what its sections put out. Linear phase has its all-pass sections behind the FIR, which leaves
   // the long input history of the FIR independent of them; the two commute.
   const bool sections=activePhase_->iirCount||nextPhase_;
   const auto run=[&]{for(std::size_t slot=0;slot<dsp::ParametricEQ::capacity;++slot)sections_->processBand(slot,l,r,m);};
   if(sections&&natural_)run();
   for(std::size_t i=0;i<m;++i)convolver_->process(l[i],r[i]);
   if(sections&&linear_)run();
   if(nextPhase_&&!convolver_->exchanging()&&!sectionsChanging()){retire(nextPhase_);nextPhase_=nullptr;}
   l+=m;r+=m;n-=m;
  }
  return true;
 }
 bool staticEQ(dsp::ParametricEQ& eq,double& l,double& r)noexcept{return staticEQ(eq,&l,&r,1);}
 bool alignDetector(double& l,double& r,double& el,double& er)noexcept{const bool valid=std::isfinite(el)&&std::isfinite(er);l=preL_.process(l);r=preR_.process(r);el=extL_.process(valid?el:0);er=extR_.process(valid?er:0);return extValid_.process(valid?1.:0.)>.5;}
 void advanced(double& l,double& r,const double* sideL=nullptr,const double* sideR=nullptr)noexcept{if(spectral_[0]){dsp::SpectralDynamics::processStereo(*spectral_[0],*spectral_[1],l,r,sideL,sideR);}l=character_[0].process(l);r=character_[1].process(r);}
 void alignDry(double& l,double& r)noexcept{l=dryL_.process(l);r=dryR_.process(r);}
 void alignMonitor(double& l,double& r)noexcept{l=monL_.process(l);r=monR_.process(r);}
};
}

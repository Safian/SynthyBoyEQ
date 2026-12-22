#pragma once
#include <FFT/FFT.h>
#include <SpectralDynamics/ParameterContract.h>
#include <SpectralDynamics/SpectralGainMath.h>
#include <DynamicsGainComputer/DynamicsGainComputer.h>
#include <EnvelopeFollower/EnvelopeFollower.h>
#include <EnvelopeFollower/LevelReference.h>
#include <vector>
#include <array>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <optional>
namespace synthyboy::dsp {
struct SpectralConfig {double thresholdDb=spectral_parameters::thresholdDb_default,rangeDb=spectral_parameters::rangeDb_default,ratio=dynamics_parameters::ratioDefault,attackMs=spectral_parameters::attackMs_default,releaseMs=spectral_parameters::releaseMs_default;double lowHz=spectral_parameters::lowHz_default,highHz=spectral_parameters::highHz_default,tiltDbPerOct=spectral_parameters::tilt_default;double density=spectral_parameters::density_default;bool stereoLink=spectral_parameters::stereoLink_default;bool autoTiming=envelope_parameters::autoTimingDefault;bool autoThreshold=spectral_parameters::autoThreshold_default,autoRange=spectral_parameters::autoRange_default;bool externalSidechain=spectral_parameters::externalSidechain_default;};
class SpectralDynamics {
public:
 // Prepared coefficients are independent of running STFT/envelope history.
 class PreparedConfig {friend class SpectralDynamics;SpectralConfig config_{};EnvelopeFollower envelope_{};double fs_=0,thresholdAlpha_=0,rangeAlpha_=0;std::size_t size_=0;double thresholdAmplitude_=0;};
private:
 std::uint64_t completedFrames_=0;
 RealFFT32 fft_;std::size_t n_,hop_,pos_=0;double fs_,sum_=0,slope_=0,thresholdAmplitude_=0;SpectralConfig c_{};
 std::vector<float> window_,input_,sideInput_;std::vector<double> gain_,prefix_,binTilt_;std::vector<std::complex<float>> bins_,sideBins_;
 enum class FrameOutput { Silent, Unity, Filtered };
 struct Frame {
  std::vector<std::complex<float>> packed;
  bool pendingInverse=false;
  FrameOutput output=FrameOutput::Silent;
 };
 std::array<Frame,2> frames_;
 static constexpr std::size_t synthesisChunkSize=64;
 std::size_t synthesisChunk_;
 std::array<double,synthesisChunkSize> readout_{};
 Frame& currentFrame() noexcept{return frames_[pos_>=hop_];}
std::size_t sideValid_=0;EnvelopeFollower envelope_;std::vector<double> env_;
 std::vector<LevelReference> references_;std::vector<double> rangeMean_;double thresholdAlpha_=0,rangeAlpha_=0;
 std::optional<PreparedConfig> pending_;
 void apply(const PreparedConfig& p,bool clear)noexcept {
  const auto& c=p.config_;const bool detectorChanged=clear||c_.externalSidechain!=c.externalSidechain||c_.stereoLink!=c.stereoLink;
  const bool thresholdChanged=detectorChanged||c_.autoThreshold!=c.autoThreshold,rangeChanged=detectorChanged||c_.autoRange!=c.autoRange;
  const bool timingChanged=detectorChanged||c_.attackMs!=c.attackMs||c_.releaseMs!=c.releaseMs||c_.autoTiming!=c.autoTiming;
  thresholdAlpha_=p.thresholdAlpha_;rangeAlpha_=p.rangeAlpha_;slope_=1.-1./c.ratio;thresholdAmplitude_=p.thresholdAmplitude_;c_=c;
  if(timingChanged)envelope_.applyPrepared(p.envelope_);
  if(detectorChanged)std::fill(env_.begin(),env_.end(),0.);
  if(thresholdChanged)for(auto& reference:references_)reference.reset();
  if(rangeChanged)std::fill(rangeMean_.begin(),rangeMean_.end(),0.);
 }
 void applyPending()noexcept{if(pending_){apply(*pending_,false);pending_.reset();}}
 std::complex<float> windowedPair(const std::vector<float>& samples,std::size_t frameStart,std::size_t sample)const noexcept{
  const auto offset=(frameStart+sample)&(n_-1);
  return {samples[offset]*window_[sample],samples[offset+1]*window_[sample+1]};
 }
 void prepareForward(const std::vector<float>& samples,std::vector<std::complex<float>>& packed,
                     std::size_t remaining)noexcept{
  const auto frameStart=(pos_+remaining)&(n_-1);
  const auto newest=(n_-remaining-2)/2,group=fft_.packedIndexForReversed(newest);
  const auto quarter=n_/4,sample=2*newest-3*quarter;
  fft_.prepareForwardGroup(packed.data()+(group&~std::size_t{3}),
                           windowedPair(samples,frameStart,sample),
                           windowedPair(samples,frameStart,sample+2*quarter),
                           windowedPair(samples,frameStart,sample+quarter),
                           windowedPair(samples,frameStart,sample+3*quarter));
  if(hop_>=16&&remaining<quarter/4)
   fft_.prepareForwardNextGroup(packed.data()+(group&~std::size_t{15}));
 }
 void analyzeFrame()noexcept{
  const auto lanes=hop_>=16?16:4;
  fft_.forwardPreparedInPlace(bins_.data(),lanes);
  if(c_.externalSidechain&&sideValid_==n_)
   fft_.forwardPreparedInPlace(sideBins_.data(),lanes);
 }
 static double maxMagnitude(std::complex<float> a,const std::complex<float>* b)noexcept{
  const float ar=a.real(),ai=a.imag();
  float sq=ar*ar+ai*ai;
  if(b){const float br=b->real(),bi=b->imag();const float bsq=br*br+bi*bi;if(bsq>sq)sq=bsq;}
  if(sq>=1e-30f&&std::isfinite(sq))return static_cast<double>(std::sqrt(sq));
  return std::max(magnitude(a),b?magnitude(*b):0.);
 }
 static double magnitude(std::complex<double> bin)noexcept{
  const double squared=std::norm(bin);
  if(squared>=1e-300&&std::isfinite(squared))return std::sqrt(squared);
  if(bin.real()==0.&&bin.imag()==0.)return 0.;
  return std::abs(bin);
 }
 void computeGain(const SpectralDynamics* peer=nullptr)noexcept{
  if(c_.externalSidechain&&(sideValid_!=n_||(peer&&peer->sideValid_!=n_))){std::fill(gain_.begin(),gain_.end(),0.);return;}
  const auto& detector=c_.externalSidechain?sideBins_:bins_;
  const auto* other=peer?&(c_.externalSidechain?peer->sideBins_:peer->bins_):nullptr;
  const double hzStep=fs_/n_;
  const double scale=2./sum_;
  // The manual hard-knee case can compare in linear amplitude. With
  // density at 100%, this path also needs no neighborhood prefix sums.
  if(!c_.autoThreshold&&!c_.autoRange&&c_.tiltDbPerOct==0.&&c_.density==1.){
   const double range=std::abs(c_.rangeDb);
   for(std::size_t k=0;k<=hop_;++k){
    const double hz=k*hzStep;
    const double detectorMagnitude=maxMagnitude(detector[k],other?&(*other)[k]:nullptr);
    const double amplitude=envelope_.processMagnitude(detectorMagnitude*((k==0||k==hop_)?scale*.5:scale),env_[k]);
    double gain=0.;
    if(amplitude>thresholdAmplitude_&&range>0.&&slope_>0.&&hz>=c_.lowHz&&hz<=c_.highHz)
     gain=std::min(range,slope_*std::max(0.,spectral_detail::gainMath.levelDb(amplitude)-c_.thresholdDb));
    gain_[k]=gain==0.?0.:std::copysign(gain,c_.rangeDb);
   }
   return;
  }
  std::size_t first=gain_.size(),last=0;
  prefix_[0]=0;
  for(std::size_t k=0;k<=n_/2;++k){
   const double hz=k*hzStep;
   const double a=envelope_.processMagnitude(maxMagnitude(detector[k],other?&(*other)[k]:nullptr)*((k==0||k==n_/2)?1.:2.)/sum_,env_[k]);
   double g=0;
   if(hz>=c_.lowHz&&hz<=c_.highHz){
    first=std::min(first,k);last=k;
    const double amplitude=std::max(a,1e-15);
    double db=spectral_detail::gainMath.levelDb(amplitude);
    if(c_.autoThreshold&&std::abs(db-spectral_parameters::autoThreshold_silenceDb)<1e-12)
     db=20*std::log10(amplitude);
    double threshold=c_.thresholdDb;
    bool ready=true;
    if(c_.autoThreshold){
     const auto ref=references_[k].update(db,thresholdAlpha_,spectral_parameters::autoThreshold_silenceDb);
     ready=ref.has_value();
     if(ref)threshold=std::clamp(*ref+spectral_parameters::autoThreshold_marginDb,spectral_parameters::thresholdDb_min,spectral_parameters::thresholdDb_max);
    }
    const double t=threshold+c_.tiltDbPerOct*binTilt_[k];
    if(ready)g=std::copysign(std::min(std::abs(c_.rangeDb),slope_*std::max(0.,db-t)),c_.rangeDb);
    if(c_.autoRange){const double magnitude=std::abs(g);rangeMean_[k]=exponentialMean(rangeMean_[k],magnitude,rangeAlpha_);if(!std::isfinite(rangeMean_[k])||rangeMean_[k]<1e-300)rangeMean_[k]=0.;const double cap=std::min(std::abs(c_.rangeDb),rangeMean_[k]+spectral_parameters::autoRange_headroomDb);g=std::copysign(std::min(magnitude,cap),g);}
   }
   gain_[k]=g;prefix_[k+1]=prefix_[k]+g;
  }
  const double radius=(1-c_.density)*spectral_parameters::density_radius;
  const auto lower=static_cast<std::size_t>(radius);const double mix=radius-lower;
  if(first<=last&&radius>0){
   auto average=[&](std::size_t k,std::size_t r){const auto lo=std::max(first,k>r?k-r:0),hi=std::min(last,k+r);return (prefix_[hi+1]-prefix_[lo])/static_cast<double>(hi-lo+1);};
   for(std::size_t k=first;k<=last;++k){const auto a=average(k,lower),b=mix>0?average(k,lower+1):a;gain_[k]=std::clamp(a+(b-a)*mix,std::min(0.,c_.rangeDb),std::max(0.,c_.rangeDb));}
  }
 }
 void synthesize(const std::vector<double>& gains)noexcept{
  ++completedFrames_;
  bool changed=false;
  for(std::size_t k=0;k<=hop_;++k){
   if(gains[k]!=0.){changed=true;break;}
  }
  auto& frame=currentFrame();
  frame.output=changed?FrameOutput::Filtered:FrameOutput::Unity;
  frame.pendingInverse=changed;
 }
 template<bool Add>
 void renderWindow(Frame& frame,std::size_t offset) noexcept {
  const auto* window=window_.data()+offset;
  auto write=[&](std::size_t i,double value) {
   if constexpr(Add)readout_[i]+=value;
   else readout_[i]=value;
  };
  switch(frame.output){
   case FrameOutput::Silent:
    if constexpr(!Add)std::fill_n(readout_.begin(),synthesisChunk_,0.);
    return;
   case FrameOutput::Unity:
    for(std::size_t i=0;i<synthesisChunk_;++i)
     write(i,(input_[pos_+i]*window[i])*window[i]);
    return;
   case FrameOutput::Filtered: {
    const auto first=offset/2;
    if constexpr(Add){
     if(offset==0&&frame.pendingInverse){
      frame.pendingInverse=false;
      for(std::size_t k=0;k<=hop_;++k){
       const double g=gain_[k];
       if(g!=0.)bins_[k]*=static_cast<float>(spectral_detail::gainMath.linearGain(g));
      }
      fft_.beginInverse(bins_.data(),frame.packed.data());
     }
     // The first output row prepares the matching columns for every row.
     const auto columns=fft_.inverseColumnCount();
     if(first<columns)
      fft_.finishInverseColumns(frame.packed.data(),first,std::min(columns,first+synthesisChunk_/2));
    }
    const auto* samples=frame.packed.data()+first;
    for(std::size_t i=0;i<synthesisChunk_;i+=2){
     const auto sample=samples[i/2];
     write(i,sample.real()*window[i]);
     write(i+1,sample.imag()*window[i+1]);
    }
    return;
   }
  }
 }
 void frame()noexcept{analyzeFrame();computeGain();synthesize(gain_);}
 double advance(double x,const double* side=nullptr)noexcept{
  // Keep the sidechain history even when the internal detector is selected.
  if(side&&std::isfinite(*side)){sideInput_[pos_]=static_cast<float>(*side);sideValid_=std::min(n_,sideValid_+1);}else{sideInput_[pos_]=0;if(c_.externalSidechain&&sideValid_){std::fill(env_.begin(),env_.end(),0.);for(auto& ref:references_)ref.reset();std::fill(rangeMean_.begin(),rangeMean_.end(),0.);}sideValid_=0;}
  const auto index=pos_&(synthesisChunk_-1);
  if(index==0){
   // Both windows refer to the same delayed input. Render only the
   // tranche now due, before its input history starts being overwritten.
   const auto offset=pos_&(hop_-1);
   const bool newest=pos_>=hop_;
   renderWindow<false>(frames_[!newest],hop_+offset);
   renderWindow<true>(frames_[newest],offset);
  }
  const double y=readout_[index];
  input_[pos_]=std::isfinite(x)?static_cast<float>(x):0.f;pos_=(pos_+1)&(n_-1);
  if((pos_&1)==0){
   const auto remaining=(-pos_)&(hop_-1);
   if(remaining<n_/4){
    prepareForward(input_,bins_,remaining);
    // If a sidechain is valid for this frame, every pair in the final
    // quarter was valid, including when a detector change was scheduled.
    if(sideValid_>=2)prepareForward(sideInput_,sideBins_,remaining);
   }
  }
  if(!std::isfinite(y)){reset();return 0.;}
  return y;
 }

public:
 SpectralDynamics(std::size_t n,double fs):fft_(n),n_(n),hop_(n/2),fs_(fs),window_(n),input_(n),gain_(n/2+1),prefix_(n/2+2),sideInput_(n),binTilt_(n/2+1),bins_(n/2+1),sideBins_(n/2+1),synthesisChunk_(std::min(synthesisChunkSize,hop_)),env_(n/2+1),references_(n/2+1),rangeMean_(n/2+1){if(n<16||n>8192||!std::isfinite(fs)||fs<8000||fs>768000)throw std::invalid_argument("spectral configuration");for(auto& frame:frames_){frame.packed.resize(hop_);}const double pi=3.14159265358979323846;for(std::size_t i=0;i<n;++i){window_[i]=std::sqrt(.5-.5*std::cos(2*pi*i/n));sum_+=window_[i];}for(std::size_t k=0;k<=hop_;++k)binTilt_[k]=std::log2(std::max(k*fs_/n_,20.)/1000.);configure(c_);}
 static bool validConfig(SpectralConfig c)noexcept {
  using namespace spectral_parameters;
  const auto in=[](double x,double lo,double hi){return std::isfinite(x)&&x>=lo&&x<=hi;};
  if(!in(c.thresholdDb,thresholdDb_min,thresholdDb_max)||!in(c.rangeDb,rangeDb_min,rangeDb_max)||!in(c.ratio,dynamics_parameters::ratioMin,dynamics_parameters::ratioMax)||!in(c.attackMs,attackMs_min,attackMs_max)||!in(c.releaseMs,releaseMs_min,releaseMs_max)||!in(c.lowHz,lowHz_min,lowHz_max)||!in(c.highHz,highHz_min,highHz_max)||c.highHz<c.lowHz||!in(c.tiltDbPerOct,tilt_min,tilt_max)||!in(c.density,density_min,density_max))return false;
  return true;
 }
 std::optional<PreparedConfig> prepareConfig(SpectralConfig c)const noexcept {
  if(!validConfig(c))return {};
  auto ta=exponentialMeanCoefficient(fs_/hop_,spectral_parameters::autoThreshold_trackingMs),ra=exponentialMeanCoefficient(fs_/hop_,spectral_parameters::autoRange_trackingMs);if(!ta||!ra)return {};
  PreparedConfig p;p.config_=c;p.fs_=fs_;p.size_=n_;p.thresholdAlpha_=*ta;p.rangeAlpha_=*ra;p.thresholdAmplitude_=std::pow(10.,c.thresholdDb/20.);
  if(!p.envelope_.configure(fs_/hop_,c.attackMs,c.releaseMs,DetectorMode::Peak,c.autoTiming))return {};
  return p;
 }
 bool accepts(const PreparedConfig& p)const noexcept{return p.fs_==fs_&&p.size_==n_;}
 // Called by audio owner at an event offset; last event before a frame wins.
 bool schedule(const PreparedConfig& p)noexcept{if(!accepts(p))return false;pending_=p;return true;}
 bool configure(SpectralConfig c)noexcept {auto p=prepareConfig(c);if(!p)return false;pending_.reset();sideValid_=0;apply(*p,true);return true;}
 std::size_t latency()const noexcept{return n_;}const std::vector<double>& gainDb()const noexcept{return gain_;} // owner thread only
 std::uint64_t completedFrames()const noexcept{return completedFrames_;} // owner thread, like gainDb()
 void reset()noexcept{completedFrames_=0;applyPending();pos_=sideValid_=0;std::fill(sideInput_.begin(),sideInput_.end(),0.);std::fill(input_.begin(),input_.end(),0.);for(auto& frame:frames_){frame.output=FrameOutput::Silent;frame.pendingInverse=false;}std::fill(gain_.begin(),gain_.end(),0.);std::fill(env_.begin(),env_.end(),0.);for(auto& reference:references_){reference.reset();}std::fill(rangeMean_.begin(),rangeMean_.end(),0.);}
 double process(double x,const double* side=nullptr)noexcept{const double y=advance(x,side);if((pos_&(hop_-1))==0){applyPending();frame();}return y;}
 // Pair must be identically configured and reset together; only the left envelope owns linked detection.
 static void processStereo(SpectralDynamics& left,SpectralDynamics& right,double& l,double& r,const double* sideL=nullptr,const double* sideR=nullptr)noexcept{
  if(&left==&right||left.n_!=right.n_||left.fs_!=right.fs_||left.pos_!=right.pos_){l=r=0;return;}
  if(left.c_.externalSidechain&&left.c_.stereoLink&&(!sideL||!std::isfinite(*sideL)||!sideR||!std::isfinite(*sideR))){sideL=sideR=nullptr;}
  l=left.advance(l,sideL);r=right.advance(r,sideR);
  if((left.pos_&(left.hop_-1))==0){left.applyPending();right.applyPending();if(!left.c_.stereoLink){left.frame();right.frame();return;}left.analyzeFrame();right.analyzeFrame();left.computeGain(&right);std::copy(left.gain_.begin(),left.gain_.end(),right.gain_.begin());left.synthesize(left.gain_);right.synthesize(left.gain_);}
 }
};
}

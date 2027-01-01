#pragma once
#include <FFT/FFT.h>
#include <SpectralDynamics/ParameterContract.h>
#include <SpectralDynamics/SpectralGainMath.h>
#include <DynamicsGainComputer/DynamicsGainComputer.h>
#include <EnvelopeFollower/EnvelopeFollower.h>
#include <vector>
#include <array>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <optional>
// Frames per FFT length (hop = N/overlap): 4 or 2.
#ifndef SYNTHYBOY_SPECTRAL_OVERLAP
#define SYNTHYBOY_SPECTRAL_OVERLAP 4
#endif
namespace synthyboy::dsp {
struct SpectralConfig {double thresholdDb=spectral_parameters::thresholdDb_default,rangeDb=spectral_parameters::rangeDb_default,ratio=dynamics_parameters::ratioDefault,attackMs=spectral_parameters::attackMs_default,releaseMs=spectral_parameters::releaseMs_default;double lowHz=spectral_parameters::lowHz_default,highHz=spectral_parameters::highHz_default,tiltDbPerOct=spectral_parameters::tilt_default;double density=spectral_parameters::density_default;bool stereoLink=spectral_parameters::stereoLink_default;bool autoTiming=envelope_parameters::autoTimingDefault;bool autoThreshold=spectral_parameters::autoThreshold_default,autoRange=spectral_parameters::autoRange_default;bool externalSidechain=spectral_parameters::externalSidechain_default;bool delta=spectral_parameters::delta_default,bypass=spectral_parameters::bypass_default;};
class SpectralDynamics {
public:
 static constexpr std::size_t defaultOverlap=SYNTHYBOY_SPECTRAL_OVERLAP;
 static_assert(defaultOverlap==2||defaultOverlap==4);
 // Prepared coefficients are independent of running STFT/envelope history.
 class PreparedConfig {friend class SpectralDynamics;SpectralConfig config_{};EnvelopeFollower envelope_{};double fs_=0,lowOct_=0,highOct_=0,spreadRate_=0;std::size_t size_=0,overlap_=0;};
private:
 std::uint64_t completedFrames_=0;
 RealFFT32 fft_;std::size_t n_,overlap_,hop_,pos_=0;
 // The first and the last `slack_` samples of a frame have no weight. So a frame can be analysed from `slack_` samples before its end, and its
 // output is due `slack_` samples after it: the work is spread over 2*slack_ samples, in steps of slack_/4. Short frames are done at once.
 std::size_t slack_;double fs_,lowOct_=0,highOct_=0,spreadRate_=0;SpectralConfig c_{};
 std::vector<float> window_,synthesisWindow_,input_,sideInput_;std::vector<std::complex<float>> bins_,sideBins_;
 enum class FrameOutput { Silent, Unity, Filtered };
 struct Frame {
  std::vector<std::complex<float>> packed;
  bool pendingInverse=false;
  FrameOutput output=FrameOutput::Silent;
 };
 static constexpr std::size_t maxOverlap=4;
 std::array<Frame,maxOverlap> frames_;
 static constexpr std::size_t synthesisChunkSize=64;
 std::size_t synthesisChunk_;
 std::array<double,synthesisChunkSize> readout_{};
 // A span of bins in cell coordinates: bin k covers [k, k+1). Its edges may cut a cell.
 struct Edge {std::uint32_t cell;float part;};
 struct Span {Edge lo,hi;float width;};
 // The gain law runs on points: every bin up to `denseBins`, then steps of 1/denseBins of the frequency (1/89 octave), 15 of them inside
 // the 1/6-octave band that the detector reads. The bins between two points take the straight line between their gains.
 static constexpr std::size_t denseBins=128;
 std::vector<std::uint32_t> point_;
 std::vector<Span> band_,around_;
 std::vector<float> pointOct_,pointTilt_,pointStep_,weight_,power_,factor_;
 std::vector<double> prefix_,gain_,spread_;
 std::size_t sideValid_=0;bool sideFrame_=false;EnvelopeFollower envelope_;std::vector<double> env_,sustained_;
 std::optional<PreparedConfig> pending_;
 void apply(const PreparedConfig& p,bool clear)noexcept {
  const auto& c=p.config_;const bool detectorChanged=clear||c_.externalSidechain!=c.externalSidechain||c_.stereoLink!=c.stereoLink;
  const bool timingChanged=detectorChanged||c_.attackMs!=c.attackMs||c_.releaseMs!=c.releaseMs||c_.autoTiming!=c.autoTiming;
  const bool edgesChanged=clear||lowOct_!=p.lowOct_||highOct_!=p.highOct_;
  lowOct_=p.lowOct_;highOct_=p.highOct_;spreadRate_=p.spreadRate_;c_=c;
  if(envelope_.automatic()!=p.envelope_.automatic())for(std::size_t k=0;k<env_.size();++k)EnvelopeFollower::foldStages(env_[k],sustained_[k]);
  if(timingChanged)envelope_.applyPrepared(p.envelope_);
  if(detectorChanged)clearEnvelopes();
  if(edgesChanged)setWeights();
 }
 void applyPending()noexcept{if(pending_){apply(*pending_,false);pending_.reset();}}
 void clearEnvelopes()noexcept{std::fill(env_.begin(),env_.end(),0.);std::fill(sustained_.begin(),sustained_.end(),0.);}
 // Full weight between lowHz and highHz, a smooth fall over the edge width outside them.
 void setWeights()noexcept{
  const double perOct=1./spectral_parameters::lowHz_edgeOctaves;
  for(std::size_t k=0;k<weight_.size();++k){
   const double outside=std::max(lowOct_-pointOct_[k],pointOct_[k]-highOct_);
   const double t=std::clamp(1.-outside*perOct,0.,1.);
   weight_[k]=static_cast<float>(t*t*(3.-2.*t));
  }
 }
 std::complex<float> windowedPair(const std::vector<float>& samples,std::size_t frameStart,std::size_t sample)const noexcept{
  const auto offset=(frameStart+sample)&(n_-1);
  return {samples[offset]*window_[sample],samples[offset+1]*window_[sample+1]};
 }
 // Windows the pair `arrival` samples into the last quarter of the frame, which ends `remaining` samples from now.
 void prepareForward(const std::vector<float>& samples,std::vector<std::complex<float>>& packed,
                     std::size_t arrival,std::size_t remaining)noexcept{
  const auto frameStart=(pos_+remaining)&(n_-1);
  const auto quarter=n_/4,sample=arrival,group=fft_.packedIndexForReversed((3*quarter+arrival)/2);
  fft_.prepareForwardGroup(packed.data()+(group&~std::size_t{3}),
                           windowedPair(samples,frameStart,sample),
                           windowedPair(samples,frameStart,sample+2*quarter),
                           windowedPair(samples,frameStart,sample+quarter),
                           windowedPair(samples,frameStart,sample+3*quarter));
  if(n_>=32&&arrival>=quarter-quarter/4)
   fft_.prepareForwardNextGroup(packed.data()+(group&~std::size_t{15}));
 }
 void prepareForward(std::size_t arrival,std::size_t remaining)noexcept{
  prepareForward(input_,bins_,arrival,remaining);
  // A frame uses the sidechain only if all of its samples were valid, and then every pair came through here.
  if(sideValid_>=2)prepareForward(sideInput_,sideBins_,arrival,remaining);
 }
 void analyzeFrame()noexcept{
  const auto lanes=n_>=32?16:4;
  fft_.forwardPreparedInPlace(bins_.data(),lanes);
  sideFrame_=sideValid_>=n_-slack_;   // the samples that are still to come have no weight
  if(c_.externalSidechain&&sideFrame_)
   fft_.forwardPreparedInPlace(sideBins_.data(),lanes);
 }
 double sum(const Span& s)const noexcept{
  const double hi=prefix_[s.hi.cell]+static_cast<double>(s.hi.part)*power_[s.hi.cell];
  const double lo=prefix_[s.lo.cell]+static_cast<double>(s.lo.part)*power_[s.lo.cell];
  return std::max(0.,hi-lo);
 }
 static double powerDb(double power)noexcept{return .5*spectral_detail::gainMath.levelDb(std::max(power,1e-30));}
 void computeGain(const SpectralDynamics* peer=nullptr)noexcept{
  const std::size_t bins=gain_.size(),points=point_.size();
  if(c_.externalSidechain&&(!sideFrame_||(peer&&!peer->sideFrame_))){
   std::fill(gain_.begin(),gain_.end(),0.);std::fill(factor_.begin(),factor_.end(),c_.delta?0.f:1.f);return;
  }
  const auto& detector=c_.externalSidechain?sideBins_:bins_;
  const auto* other=peer?&(c_.externalSidechain?peer->sideBins_:peer->bins_):nullptr;
  prefix_[0]=0;
  for(std::size_t k=0;k<bins;++k){
   float power=std::norm(detector[k]);
   if(other)power=std::max(power,std::norm((*other)[k]));
   if(!std::isfinite(power))power=0.f;
   power_[k]=power;prefix_[k+1]=prefix_[k]+power;
  }
  // A full-scale sine reads 0 dB at every FFT length: the band holds its whole main lobe, and dividing by the sum of the
  // squared window takes the window's noise bandwidth out. That sum is N/2 for the square-root Hann window.
  const double calibration=8./(static_cast<double>(n_)*n_);
  const double silence=std::pow(10.,spectral_parameters::autoThreshold_silenceDb/10.)/calibration;
  const double range=std::abs(c_.rangeDb),knee=spectral_parameters::kneeDb;
  const bool excessNeeded=c_.autoThreshold||c_.autoRange;
  for(std::size_t k=0;k<points;++k){
   const double band=sum(band_[k]);
   const double level=powerDb(band*calibration);
   // How far the band stands above the rest of its neighbourhood in this frame, per bin of bandwidth.
   double excess=0;
   if(excessNeeded){
    const double rest=std::max(0.,sum(around_[k])-band)/std::max(1e-3f,around_[k].width-band_[k].width);
    excess=powerDb(band/band_[k].width/(rest+silence*.01));
   }
   double over;
   if(!c_.autoThreshold)over=level-(c_.thresholdDb+c_.tiltDbPerOct*pointTilt_[k]);
   else if(level<spectral_parameters::autoThreshold_silenceDb)over=-knee;
   else over=excess-std::max(spectral_parameters::autoThreshold_minMarginDb,spectral_parameters::autoThreshold_marginDb+c_.tiltDbPerOct*pointTilt_[k]);
   double wanted=0;
   if(over>-.5*knee)wanted=-dynamicGainDb(over,0.,c_.ratio,knee,range,DynamicsMode::CompressAbove).value_or(0.);
   if(c_.autoRange)wanted=std::min(wanted,std::max(0.,excess)+spectral_parameters::autoRange_headroomDb);
   // Attack and release act on the reduction itself.
   double held=envelope_.processMagnitude(wanted,env_[k],sustained_[k]);
   if(wanted==0.&&held<1e-4){held=0.;env_[k]=sustained_[k]=0.;}
   spread_[k]=std::min(held,range)*weight_[k];
  }
  if(spreadRate_>0){
   // Widen every cut to both sides over a fraction of an octave. Taking the maximum keeps the depth at the peak.
   const auto decay=[&](std::size_t k){const double x=spreadRate_*pointStep_[k];return 1./(1.+x*(1.+.5*x));};
   for(std::size_t k=2;k<points;++k)spread_[k]=std::max(spread_[k],spread_[k-1]*decay(k));
   for(std::size_t k=points-1;k>1;--k)spread_[k-1]=std::max(spread_[k-1],spread_[k]*decay(k));
  }
  double lastGain=0;float lastFactor=c_.delta?0.f:1.f;
  for(std::size_t k=0;k<points;++k){
   double g=std::min(spread_[k],range*weight_[k]);
   if(g<1e-4||c_.bypass)g=0.;
   const double gain=g==0.?0.:std::copysign(g,c_.rangeDb);
   const float linear=g==0.?1.f:static_cast<float>(spectral_detail::gainMath.linearGain(gain)),factor=c_.delta?1.f-linear:linear;
   const std::size_t to=point_[k],from=k?point_[k-1]+1:to;
   if(from<to){
    const std::size_t count=to-from+1;const double gainStep=(gain-lastGain)/count;const float factorStep=(factor-lastFactor)/static_cast<float>(count);
    for(std::size_t i=1;i<count;++i){gain_[from+i-1]=lastGain+gainStep*i;factor_[from+i-1]=lastFactor+factorStep*static_cast<float>(i);}
   }
   gain_[to]=lastGain=gain;factor_[to]=lastFactor=factor;
  }
 }
 static std::vector<std::uint32_t> gridOf(std::size_t n){
  std::vector<std::uint32_t> out;const std::size_t last=n/2;
  for(std::size_t k=0;k<last;k+=std::max<std::size_t>(1,k/denseBins))out.push_back(static_cast<std::uint32_t>(k));
  out.push_back(static_cast<std::uint32_t>(last));return out;
 }
 void synthesize()noexcept{
  ++completedFrames_;
  bool changed=false;
  for(const double g:gain_)if(g!=0.){changed=true;break;}
  auto& frame=frames_[pos_/hop_];
  // Delta is the dry frame minus the processed frame: nothing where no bin changes.
  frame.output=changed?FrameOutput::Filtered:c_.delta?FrameOutput::Silent:FrameOutput::Unity;
  frame.pendingInverse=changed;
 }
 void invertFrame()noexcept{
  auto& frame=frames_[pos_/hop_];
  if(!frame.pendingInverse)return;
  frame.pendingInverse=false;
  for(std::size_t k=0;k<factor_.size();++k)
   if(factor_[k]!=1.f)bins_[k]*=factor_[k];
  fft_.beginInverse(bins_.data(),frame.packed.data());
  fft_.finishInverseColumns(frame.packed.data(),0,std::min(slack_/2,fft_.inverseColumnCount()));   // the rows before the first one that is due
 }
 template<bool Add>
 void renderWindow(Frame& frame,std::size_t offset) noexcept {
  const auto* window=synthesisWindow_.data()+offset;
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
     write(i,(input_[pos_+i]*window_[offset+i])*window[i]);
    return;
   case FrameOutput::Filtered: {
    const auto first=offset/2;
    if constexpr(Add){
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
 // The steps of the frame of a stereo pair, or of `left` alone. The frame ends at step 4.
 static constexpr std::size_t frameSteps=7;
 static void frameStep(SpectralDynamics& left,SpectralDynamics* right,std::size_t step)noexcept{
  const bool linked=right&&left.c_.stereoLink;
  switch(step){
   case 0:left.applyPending();if(right)right->applyPending();left.analyzeFrame();break;
   case 2:if(right)right->analyzeFrame();break;
   case 3:if(!linked)left.computeGain();break;
   case 4:
    if(linked){left.computeGain(right);std::copy(left.gain_.begin(),left.gain_.end(),right->gain_.begin());std::copy(left.factor_.begin(),left.factor_.end(),right->factor_.begin());}
    else if(right)right->computeGain();
    left.synthesize();if(right)right->synthesize();break;
   case 5:left.invertFrame();break;
   case 6:if(right)right->invertFrame();break;
   default:break;
  }
 }
 static void frameWork(SpectralDynamics& left,SpectralDynamics* right=nullptr)noexcept{
  const auto at=(left.pos_+left.slack_)&(left.hop_-1),pace=left.slack_/4;
  if(!pace){if(at==0)for(std::size_t step=0;step<frameSteps;++step)frameStep(left,right,step);}
  else if(at<2*left.slack_&&(at&(pace-1))==0)frameStep(left,right,at/pace);
 }
 static float bounded(double x)noexcept{return std::isfinite(x)?static_cast<float>(std::clamp(x,-1e9,1e9)):0.f;}
 double advance(double x,const double* side=nullptr)noexcept{
  // Keep the sidechain history even when the internal detector is selected.
  if(side&&std::isfinite(*side)){sideInput_[pos_]=bounded(*side);sideValid_=std::min(n_,sideValid_+1);}else{sideInput_[pos_]=0;if(c_.externalSidechain&&sideValid_)clearEnvelopes();sideValid_=0;}
  const auto index=pos_&(synthesisChunk_-1);
  if(index==0){
   // All frames refer to the same delayed input. Render only the tranche now due, before its input history starts being
   // overwritten. The newest frame comes last, and not before it has weight.
   const auto offset=pos_&(hop_-1),newest=pos_/hop_;
   for(std::size_t age=overlap_;age-->0;){
    auto& due=frames_[(newest+overlap_-age)&(overlap_-1)];
    if(age==0&&offset<slack_)break;
    if(age==overlap_-1)renderWindow<false>(due,age*hop_+offset);
    else renderWindow<true>(due,age*hop_+offset);
   }
  }
  const double y=readout_[index];
  input_[pos_]=bounded(x);pos_=(pos_+1)&(n_-1);
  if((pos_&1)==0){
   const auto remaining=(-pos_)&(hop_-1),quarter=n_/4;
   if(remaining<quarter){
    // The storage of the spectrum is in use until `slack_` samples after the last frame, and is complete `slack_` samples before this one ends.
    // The pairs that arrive outside that span are taken together with those next to it.
    const auto arrival=quarter-2-remaining;
    if(arrival>=slack_&&arrival<quarter-slack_){
     if(arrival<2*slack_)prepareForward(arrival-slack_,remaining);
     prepareForward(arrival,remaining);
     if(arrival>=quarter-2*slack_)prepareForward(arrival+slack_,remaining);
    }
   }
  }
  return y;
 }
 Edge edge(double cell)const noexcept{
  const double x=std::clamp(cell,0.,static_cast<double>(n_/2+1));
  const auto whole=static_cast<std::uint32_t>(x);return {whole,static_cast<float>(x-whole)};
 }
 // `bins` wide around the middle of bin k.
 Span span(std::size_t k,double bins)const noexcept{
  const auto lo=edge(k+.5-bins*.5),hi=edge(k+.5+bins*.5);
  return {lo,hi,static_cast<float>((hi.cell+static_cast<double>(hi.part))-(lo.cell+static_cast<double>(lo.part)))};
 }

public:
 SpectralDynamics(std::size_t n,double fs,std::size_t overlap=defaultOverlap):fft_(n),n_(n),overlap_(overlap),hop_(overlap?n/overlap:0),slack_(n>=2048?n/64:0),fs_(fs),window_(n),synthesisWindow_(n),input_(n),sideInput_(n),bins_(n/2+1),sideBins_(n/2+1),synthesisChunk_(std::min({synthesisChunkSize,hop_,slack_?slack_:synthesisChunkSize})),point_(gridOf(n)),band_(point_.size()),around_(point_.size()),pointOct_(point_.size()),pointTilt_(point_.size()),pointStep_(point_.size()),weight_(point_.size()),power_(n/2+2),factor_(n/2+1,1.f),prefix_(n/2+2),gain_(n/2+1),spread_(point_.size()),env_(point_.size()),sustained_(point_.size()){
  if(n<16||n>8192||(overlap!=2&&overlap!=4)||!std::isfinite(fs)||fs<8000||fs>768000)throw std::invalid_argument("spectral configuration");
  for(std::size_t j=0;j<overlap_;++j)frames_[j].packed.resize(n/2);
  const double pi=3.14159265358979323846;
  // The square root of a Hann window between the two ends without weight, divided by the sum over the frames that overlap. So the squared
  // windows of `overlap` frames add up to overlap/2.
  const auto hann=[&](std::size_t i){return i<slack_||i>=n-slack_?0.:.5-.5*std::cos(2*pi*(i-slack_)/(n-2*slack_));};
  for(std::size_t i=0;i<n;++i){
   double sum=0;for(std::size_t j=0;j<overlap_;++j)sum+=hann((i+j*hop_)&(n-1));
   const double w=std::sqrt(hann(i)/sum*overlap_/2.);window_[i]=static_cast<float>(w);synthesisWindow_[i]=static_cast<float>(w*2./overlap_);
  }
  const auto octaveWidth=[](double octaves){return std::pow(2.,octaves*.5)-std::pow(2.,-octaves*.5);};
  const double detector=octaveWidth(spectral_parameters::thresholdDb_bandOctaves),neighbourhood=octaveWidth(spectral_parameters::autoThreshold_widthOctaves);
  for(std::size_t i=0;i<point_.size();++i){
   const std::size_t k=point_[i];const double hz=k*fs_/n_;
   pointOct_[i]=static_cast<float>(std::log2(std::max(hz,1e-3)));
   pointTilt_[i]=static_cast<float>(std::log2(std::max(hz,20.)/1000.));
   pointStep_[i]=k>1?static_cast<float>(std::log(static_cast<double>(k)/point_[i-1])):0.f;
   const double width=std::max(spectral_parameters::thresholdDb_minBandBins,k*detector);
   band_[i]=span(k,width);around_[i]=span(k,std::max(3.*width,k*neighbourhood));
  }
  configure(c_);
 }
 static bool validConfig(SpectralConfig c)noexcept {
  using namespace spectral_parameters;
  const auto in=[](double x,double lo,double hi){return std::isfinite(x)&&x>=lo&&x<=hi;};
  if(!in(c.thresholdDb,thresholdDb_min,thresholdDb_max)||!in(c.rangeDb,rangeDb_min,rangeDb_max)||!in(c.ratio,dynamics_parameters::ratioMin,dynamics_parameters::ratioMax)||!in(c.attackMs,attackMs_min,attackMs_max)||!in(c.releaseMs,releaseMs_min,releaseMs_max)||!in(c.lowHz,lowHz_min,lowHz_max)||!in(c.highHz,highHz_min,highHz_max)||c.highHz<c.lowHz||!in(c.tiltDbPerOct,tilt_min,tilt_max)||!in(c.density,density_min,density_max))return false;
  return true;
 }
 std::optional<PreparedConfig> prepareConfig(SpectralConfig c)const noexcept {
  if(!validConfig(c))return {};
  PreparedConfig p;p.config_=c;p.fs_=fs_;p.size_=n_;p.overlap_=overlap_;
  // An end at (or past) its default leaves that side open: the whole spectrum from DC to Nyquist.
  p.lowOct_=c.lowHz>spectral_parameters::lowHz_default?std::log2(c.lowHz):-1e3;p.highOct_=c.highHz<spectral_parameters::highHz_default?std::log2(std::max(c.highHz,1e-3)):1e3;
  const double width=(1-c.density)*spectral_parameters::density_maxSpreadOctaves;
  p.spreadRate_=width>0?std::log(2.)/width:0.;
  if(!p.envelope_.configure(fs_/hop_,c.attackMs,c.releaseMs,DetectorMode::Peak,c.autoTiming))return {};
  return p;
 }
 bool accepts(const PreparedConfig& p)const noexcept{return p.fs_==fs_&&p.size_==n_&&p.overlap_==overlap_;}
 // Called by audio owner at an event offset; last event before a frame wins.
 bool schedule(const PreparedConfig& p)noexcept{if(!accepts(p))return false;pending_=p;return true;}
 bool configure(SpectralConfig c)noexcept {auto p=prepareConfig(c);if(!p)return false;pending_.reset();sideValid_=0;apply(*p,true);return true;}
 std::size_t latency()const noexcept{return n_;}std::size_t hop()const noexcept{return hop_;}
 std::size_t slack()const noexcept{return slack_;} // the work of a frame is spread over this many samples before and after its end
 std::size_t untilFrame()const noexcept{return hop_-(pos_&(hop_-1));} // samples up to and with the one that completes the next frame; audio owner
 const std::vector<double>& gainDb()const noexcept{return gain_;} // owner thread only, of the last completed frame; changes up to slack() samples before the next one ends
 std::uint64_t completedFrames()const noexcept{return completedFrames_;} // owner thread, like gainDb()
 void reset()noexcept{completedFrames_=0;applyPending();pos_=sideValid_=0;sideFrame_=false;std::fill(sideInput_.begin(),sideInput_.end(),0.);std::fill(input_.begin(),input_.end(),0.);for(auto& frame:frames_){frame.output=FrameOutput::Silent;frame.pendingInverse=false;}std::fill(gain_.begin(),gain_.end(),0.);std::fill(factor_.begin(),factor_.end(),1.f);clearEnvelopes();}
 double process(double x,const double* side=nullptr)noexcept{const double y=advance(x,side);frameWork(*this);return y;}
 // Pair must be identically configured and reset together; only the left envelope owns linked detection.
 static void processStereo(SpectralDynamics& left,SpectralDynamics& right,double& l,double& r,const double* sideL=nullptr,const double* sideR=nullptr)noexcept{
  if(&left==&right||left.n_!=right.n_||left.fs_!=right.fs_||left.overlap_!=right.overlap_||left.pos_!=right.pos_){l=r=0;return;}
  if(left.c_.externalSidechain&&left.c_.stereoLink&&(!sideL||!std::isfinite(*sideL)||!sideR||!std::isfinite(*sideR))){sideL=sideR=nullptr;}
  l=left.advance(l,sideL);r=right.advance(r,sideR);
  frameWork(left,&right);
 }
};
}

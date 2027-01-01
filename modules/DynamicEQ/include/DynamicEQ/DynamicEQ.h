#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <DynamicEQ/DynamicShape.h>
#include <DynamicEQ/GainLaw.h>
#include <EnvelopeFollower/EnvelopeBank.h>
#include <SidechainDetector/SidechainDetector.h>
#include <limits>
#include <DynamicEQ/ParameterContract.h>
#include <EnvelopeFollower/LevelReference.h>
#include <algorithm>
namespace synthyboy::dsp {
struct DynamicConfig {
 FilterType type=FilterType::Bell;Placement placement=Placement::Stereo;
 double frequency=eq_parameters::frequencyDefault,q=eq_parameters::qDefault;
 double rangeDb=dynamic_parameters::rangeDefault,thresholdDb=dynamics_parameters::thresholdDefault,ratio=dynamics_parameters::ratioDefault,kneeDb=dynamics_parameters::kneeDefault;
 double attackMs=envelope_parameters::attackDefault,releaseMs=envelope_parameters::releaseDefault,highPassHz=0,lowPassHz=0;
 // Gain of the static filter in front, after Gain Scale; 0 when the static band is off.
 double staticGainDb=eq_parameters::gainDefault;
 // Slope of that filter in dB/oct on the grid of sectionSlope; 0 for the plain two-pole design.
 double slope=0;
 double stereoLink=100.;
 DynamicsMode mode=DynamicsMode::CompressAbove;DetectorMode detector=DetectorMode::Peak;DetectorSource source=DetectorSource::Internal;TriggerMode trigger=TriggerMode::BandLinked;bool enabled=false;bool autoThreshold=false;bool autoTiming=envelope_parameters::autoTimingDefault;
};
// The config that runs behind `band`: staticGainDb is the gain that band's filter has after Gain Scale, 0 without an
// enabled band of the same type, and the slope is the one of the band. A type without a dynamic form stays stored as it is and
// does not run.
inline DynamicConfig behindBand(DynamicConfig c,const std::optional<BandConfig>& band,double scale) noexcept {
 c.slope=band&&band->type==c.type&&dynamicType(c.type)?sectionSlope(c.type,band->cutSlope):0.;
 c.staticGainDb=band&&band->enabled&&band->type==c.type&&dynamicType(c.type)?band->gain*scale/100.:0.;
 c.enabled=c.enabled&&dynamicType(c.type);
 return c;
}
struct DynamicTelemetry {double detectorDb=-300,appliedGainDb=0,listenLeft=0,listenRight=0;bool externalMissing=false;double effectiveThresholdDb=dynamics_parameters::thresholdDefault;};
// The moving gain of one band. It runs behind the band's static filter and applies H(gs+gd)/H(gs) (DynamicShape), where
// gd follows the detector within the Range. Attack and release act on the gain reduction in dB (Giannoulis, Massberg and
// Reiss, 2012/2013, branching form), so the times do not depend on how far the level is over the threshold. In
// ExpandBelow Attack stays the reaction to a rising level, so it acts on the Range left to go: the dips of a waveform
// then do not count as a fallen level.
class DynamicEQ {
public:
 // The longest block that runs in one piece; a longer one is split.
 static constexpr std::size_t maxBlock=DynamicFilter::maxBlock;
private:
 static constexpr unsigned controlPeriod=DynamicFilter::period;
 static constexpr double restDb=1e-6;
 DynamicTable table_{};DynamicFilter filter_{},filter2_{};SidechainDetector d1_,d2_;DynamicConfig config_{};DynamicTelemetry telemetry_{};
 // Two lanes for the level of the detectors, two for the gain reduction of Left and Right: they share attack and release.
 static constexpr std::size_t gainLane=2;
 EnvelopeBank followers_;RmsPair rms_;GainLaw law_;
 unsigned countdown_=0;
 ProgramReference reference_;ProgramReferenceTiming autoTiming_{};
 double appliedDb_=0,appliedDb2_=0,envelope_=0;
 double lawFor_=std::numeric_limits<double>::quiet_NaN();bool ready_=true,whole_=false;
 static bool between(double x,double lo,double hi) noexcept {return std::isfinite(x)&&x>=lo&&x<=hi;}
 bool above() const noexcept {return config_.mode==DynamicsMode::CompressAbove;}
 double range() const noexcept {return std::abs(config_.rangeDb);}
 // The band-linked detector: a unity-peak band pass for Bell, a one-pole side of the corner for the shelves and Tilt.
 static std::optional<BiquadCoefficients> detectorBand(double fs,const DynamicConfig& c) noexcept {
  if(c.type==FilterType::Bell){const auto terms=prepareBiquadQ(fs,c.frequency,c.q);if(!terms)return {};const auto [k,a]=*terms;return normalize(a,0,-a,1+a,-2*k,1-a);}
  if(!validFrequency(fs,c.frequency))return {};
  const double t=std::tan(pi*c.frequency/fs);
  return c.type==FilterType::LowShelf?normalize(t,t,0,1+t,t-1,0):normalize(1,-1,0,1+t,t-1,0);
 }
 void lawAt(double thresholdDb) noexcept {
  if(thresholdDb==lawFor_)return;
  lawFor_=thresholdDb;law_=GainLaw(thresholdDb,config_.ratio,config_.kneeDb,range(),config_.mode);
 }
 // The smoothed gain reduction, 0 to the Range.
 double smoothed(std::size_t channel) const noexcept {const double v=followers_.level(gainLane+channel);return std::clamp(above()?v:range()-v,0.,range());}
 void restart(double reductionDb) noexcept {for(std::size_t i=0;i<2;++i)followers_.set(gainLane+i,{above()?reductionDb:range()-reductionDb,0});}
 double movingGain(std::size_t channel=0) const noexcept {const double v=smoothed(channel);return v<restDb?0.:std::copysign(v,config_.rangeDb);}
 // Both filters at once at their gains.
 void place(double left,double right) noexcept {filter_.jump(table_,left,whole_);filter2_.jump(table_,right,whole_);}
 // Left and Right follow detectors of their own: filter_ is the left one, filter2_ the right one. Otherwise filter_ is both, and
 // both gain lanes follow the same level.
 bool independent() const noexcept {return config_.placement==Placement::Stereo&&config_.stereoLink<99.999;}
public:
 // The exact change at a given moving gain, for the response graph (control thread). The filter that process() runs
 // blends designs along the Range and stays close to it.
 static std::optional<DynamicShape> shape(double fs,const DynamicConfig& c,double gainDb) noexcept {
  if(!c.enabled)return DynamicShape{};
  if(!std::isfinite(gainDb)||!std::isfinite(c.staticGainDb))return {};
  const auto base=dynamicSections(fs,c.type,c.frequency,c.slope,c.q,c.staticGainDb);if(!base)return {};
  return dynamicShape(fs,c.type,c.frequency,c.slope,c.q,c.staticGainDb,gainDb,*base);
 }
 static std::optional<std::complex<double>> frozenResponse(double fs,const DynamicConfig& c,double frequency,double gainDb) noexcept {
  if(!c.enabled)return std::complex<double>{1};
  if(!std::isfinite(frequency)||frequency<0||frequency>fs*.5)return {};
  const auto s=shape(fs,c,gainDb);if(!s)return {};
  return s->response(2*pi*frequency/fs);
 }
 // False for an enabled band of a type without a dynamic form (dynamicType).
 bool configure(double fs,const DynamicConfig& c) noexcept {
  using namespace dynamics_parameters;
  if(!validFrequency(fs,c.frequency)||!between(c.frequency,eq_parameters::frequencyMin,eq_parameters::frequencyMax)||!between(c.q,eq_parameters::qMin,eq_parameters::qMax)||
   !between(c.staticGainDb,eq_parameters::gainMin,eq_parameters::gainMax)||
   !between(c.rangeDb,dynamic_parameters::rangeMin,dynamic_parameters::rangeMax)||!between(c.thresholdDb,thresholdMin,thresholdMax)||!between(c.ratio,ratioMin,ratioMax)||!between(c.kneeDb,kneeMin,kneeMax)||
   !between(c.attackMs,envelope_parameters::attackMin,envelope_parameters::attackMax)||!between(c.releaseMs,envelope_parameters::releaseMin,envelope_parameters::releaseMax)||
   !between(c.stereoLink,0.,100.)||!between(c.slope,0.,cut_parameters::maxSlope)||(dynamicType(c.type)&&sectionSlope(c.type,c.slope)!=c.slope)||
   (c.source!=DetectorSource::Internal&&c.source!=DetectorSource::External)||(c.trigger!=TriggerMode::Free&&c.trigger!=TriggerMode::BandLinked)||
   (c.mode!=DynamicsMode::CompressAbove&&c.mode!=DynamicsMode::ExpandBelow))return false;
  if(c.enabled&&!dynamicType(c.type))return false;
  DynamicEQ fresh;fresh.config_=c;fresh.telemetry_.effectiveThresholdDb=c.thresholdDb;
  const double rate=fs/controlPeriod;auto alpha=exponentialMeanCoefficient(rate,dynamic_parameters::autoTrackingMs);if(!alpha)return false;
  // Time constant of the band filter in front of a linked detector: Q/(pi f) for the band-pass, 1/(2 pi f) for a shelf.
  const double filterMs=c.trigger==TriggerMode::BandLinked?1000*(c.type==FilterType::Bell?c.q:.5)/(pi*c.frequency):0;
  const double windowMs=c.detector==DetectorMode::RMS?envelope_parameters::rmsWindowMs:0;
  const auto updates=[rate](double ms){return static_cast<std::uint32_t>(std::ceil(ms*rate/1000));};
  fresh.autoTiming_={*alpha,dynamic_parameters::autoSilenceDb,dynamic_parameters::autoGateDb,updates(dynamic_parameters::autoSettleMs+dynamic_parameters::autoSettleFactor*(c.attackMs+windowMs+filterMs)),updates(dynamic_parameters::autoHoldMs)};
  std::optional<BiquadCoefficients> linked;
  if(c.trigger==TriggerMode::BandLinked&&dynamicType(c.type)){linked=detectorBand(fs,c);if(!linked)return false;}
  if(c.placement!=Placement::Stereo&&c.placement!=Placement::Left&&c.placement!=Placement::Right&&c.placement!=Placement::Mid&&c.placement!=Placement::Side)return false;
  if(!fresh.d1_.configure(fs,c.highPassHz,c.lowPassHz,c.attackMs,c.releaseMs,c.detector,linked,c.autoTiming)||!fresh.d2_.configure(fs,c.highPassHz,c.lowPassHz,c.attackMs,c.releaseMs,c.detector,linked,c.autoTiming))return false;
  fresh.followers_.configure(fresh.d1_.follower());fresh.rms_.configure(fresh.d1_.follower());fresh.lawAt(c.thresholdDb);
  if(c.enabled){
   if(!fresh.table_.design(fs,c.type,c.frequency,c.slope,c.q,c.staticGainDb,c.rangeDb))return false;
   fresh.restart(0);fresh.place(0,0);
  }
  *this=fresh;return true;
 }
 void reset() noexcept {d1_.reset();d2_.reset();filter_.reset();filter2_.reset();if(config_.enabled)place(0,0);followers_.reset();rms_.reset();restart(0);appliedDb_=appliedDb2_=envelope_=0;telemetry_={};telemetry_.effectiveThresholdDb=config_.thresholdDb;countdown_=0;lawAt(config_.thresholdDb);ready_=true;reference_.reset();}
 // Audio owner. An edited band continues from the running one: level, gain and, where the signal path is the same, the
 // filter histories. A band that was off has no usable state and starts fresh. When the channels are linked they go on from the
 // larger reduction, when they part both start from the common one.
 void adoptState(const DynamicEQ& from) noexcept {
  if(!config_.enabled||!from.config_.enabled)return;
  const bool samePlacement=config_.placement==from.config_.placement,sameSignal=samePlacement&&config_.source==from.config_.source,sameBand=config_.type==from.config_.type&&config_.slope==from.config_.slope&&sharesHistory(from.config_.frequency,config_.frequency);
  if(samePlacement){d1_.adoptState(from.d1_,sameSignal,sameBand);d2_.adoptState(from.d2_,sameSignal,sameBand);}
  using Value=EnvelopeBank::Value;
  const auto fold=[&](Value v){if(followers_.automatic()!=from.followers_.automatic())EnvelopeFollower::foldStages(v.state,v.sustained);return v;};
  const std::size_t louder=from.followers_.level(0)>=from.followers_.level(1)?0:1;
  for(std::size_t i=0;i<2;++i){
   const std::size_t source=samePlacement?i:louder;const double level=from.followers_.level(source);
   followers_.set(i,fold(from.followers_.value(source)));rms_.set(i,from.config_.detector==DetectorMode::RMS?from.rms_.square(source):level*level);
  }
  const bool parted=from.independent(),sameScale=config_.mode==from.config_.mode&&range()==from.range();
  const auto carry=[&](std::size_t channel){
   if(sameScale)return fold(from.followers_.value(gainLane+channel));
   const double r=std::min(from.smoothed(channel),range());return Value{above()?r:range()-r,0.};
  };
  std::size_t left=0,right=parted?1:0;
  if(!independent()&&parted)left=right=from.smoothed(1)>from.smoothed(0)?1:0;
  followers_.set(gainLane,carry(left));followers_.set(gainLane+1,carry(right));
  if(samePlacement&&sameBand){const auto& other=parted?from.filter2_:from.filter_;if(whole_==from.whole_){filter_.adoptState(from.filter_,other);filter2_.adoptState(from.filter_,other);}}
  appliedDb_=movingGain(0);appliedDb2_=movingGain(1);envelope_=from.envelope_;
  place(appliedDb_,appliedDb2_);
  if(config_.autoThreshold&&from.config_.autoThreshold)reference_=from.reference_;
  countdown_=0;telemetry_=from.telemetry_;telemetry_.listenLeft=telemetry_.listenRight=0;   // the next sample derives threshold and bounds
 }
 const DynamicConfig& config()const noexcept{return config_;}
 bool enabled() const noexcept {return config_.enabled;}
 // The filter runs H(gs+gd) in one piece, and the static filter in front of it has to rest (see DynamicShape.h).
 bool whole() const noexcept {return whole_;}
 // Audio owner. Changes to or from that form at the running gain, with silent filter histories; see resume.
 void setWhole(bool whole) noexcept {if(!config_.enabled||whole==whole_)return;whole_=whole;place(movingGain(0),movingGain(1));}
 // The histories of the poles of H, which the static filter of the band and this one in one piece have in common. With them either
 // goes on where the other one stopped.
 BandStates history() const noexcept {
  BandStates h;if(!config_.enabled||!whole_)return h;
  h.type=config_.type;h.placement=config_.placement;h.frequency=config_.frequency;h.slope=config_.slope;h.count=table_.sections(true);
  for(std::size_t m=0;m<h.count;++m){h.state[0][m]=filter_.poles(0,m);h.state[1][m]=(independent()?filter2_:filter_).poles(1,m);}
  return h;
 }
 void resume(const BandStates& h) noexcept {
  if(!whole_||!h.fits(config_.type,config_.placement,config_.frequency,config_.slope,table_.sections(true)))return;
  for(std::size_t m=0;m<h.count;++m)for(unsigned ch=0;ch<2;++ch){filter_.setPoles(ch,m,h.state[ch][m]);filter2_.setPoles(ch,m,h.state[ch][m]);}
 }
 void process(double& l,double& r,double internalL,double internalR,const double* externalL=nullptr,const double* externalR=nullptr) noexcept {process(&l,&r,&internalL,&internalR,externalL,externalR,1);}
 // Internal samples are passed explicitly (e.g. pre-EQ). External samples are an optional host-independent bus.
 // Coefficients come from the prepared table. Configuration requires stopped processing. A block is made for finite samples, as
 // EQEngine passes them: after others the filters and followers recover, and the block is silent.
 void process(double* l,double* r,const double* internalL,const double* internalR,const double* externalL,const double* externalR,std::size_t n) noexcept {
  if(!config_.enabled||!n)return;
  if(n>maxBlock){
   for(std::size_t i=0;i<n;i+=maxBlock)process(l+i,r+i,internalL+i,internalR+i,externalL?externalL+i:nullptr,externalR?externalR+i:nullptr,std::min(maxBlock,n-i));
   return;
  }
  const bool external=config_.source==DetectorSource::External,missing=external&&(!externalL||!externalR);
  const double* keyL=external?externalL:internalL;const double* keyR=external?externalR:internalR;
  if(n==1){
   if(!std::isfinite(*l)||!std::isfinite(*r)){reset();*l=*r=0;return;}
   if(!missing&&!std::isfinite(*keyL)){d1_.reset();followers_.set(0,{});rms_.set(0,0);}
   if(!missing&&!std::isfinite(*keyR)){d2_.reset();followers_.set(1,{});rms_.set(1,0);}
  }
  if(missing){rest(l,r,n);return;}
  telemetry_.externalMissing=false;
  // The detector first, for the whole block: it hears nothing of what the filter does.
  Block a,b;
  const bool stereo=config_.placement==Placement::Stereo;
  const double only[2]={n==1&&!std::isfinite(*keyL)?0:*keyL,n==1&&!std::isfinite(*keyR)?0:*keyR};if(n==1){keyL=&only[0];keyR=&only[1];}
  if(stereo)SidechainDetector::filterStereo(d1_,d2_,keyL,keyR,a.data(),b.data(),n);
  else{std::copy_n(keyL,n,a.begin());std::copy_n(keyR,n,b.begin());for(std::size_t i=0;i<n;++i)selectComponents(config_.placement,a[i],b[i]);d1_.filter(a.data(),a.data(),n);b[n-1]=0;}
  telemetry_.listenLeft=a[n-1];telemetry_.listenRight=b[n-1];
  // What is no signal, not finite or over 360 dB, has the level 0.
  Levels level1,level2;
  const auto levels=[&](const Block& x,Levels& to){for(std::size_t i=0;i<n;++i)to[i]=float(std::abs(x[i]));std::fill_n(to.begin()+n,4,0.f);for(std::size_t i=0;i<n;i+=4){const Quad x=Quad::load(&to[i]);Quad::above(x,Quad::of(GainLaw::most),Quad::of(0),x).store(&to[i]);}};
  levels(a,level1);if(stereo)levels(b,level2);else std::fill_n(level2.begin(),n+4,0.f);
  if(config_.detector==DetectorMode::RMS)rms_.run(level1.data(),level2.data(),n);
  // Then piece by piece up to the next control tick: the followers, and the path of the filter towards the gain of the last tick.
  DynamicFilter::Path path,path2;
  for(std::size_t at=0;at<n;){
   const bool due=!countdown_;const std::size_t end=std::min(n,at+(due?controlPeriod:countdown_));
   alignas(16) float in[4*(controlPeriod+4)];const float* rest=in;std::size_t left=end-at;
   if(due){
    // The threshold follows the level at the tick, and the gain of the tick follows that threshold.
    const float now[4]={level1[at],level2[at],0,0};followers_.runHalf(now,false);tick();
   }
   lanes(&level1[at],&level2[at],end-at,in);
   if(due){followers_.runHalf(in,true);aim();countdown_=controlPeriod;rest+=4;--left;}
   followers_.run(rest,left);
   lay(path,path2,end-at);at=end;
  }
  filter(path,path2,l,r,n);
 }
private:
 using Block=std::array<double,maxBlock>;
 // Four more than a block, read by the last group of four.
 using Levels=std::array<float,maxBlock+4>;
 // Levels of both channels to the input of the followers, sample by sample.
 void lanes(const float* left,const float* right,std::size_t n,float* in) const noexcept {
  const Quad link=Quad::of(float(config_.stereoLink*.01));const bool apart=independent(),falls=above();
  const GainLaw law=law_;const bool ready=ready_;const float all=float(range());
  const auto wanted=[&](auto level){using Q=decltype(level);const Q r=ready?law(level):Q::of(0);return falls?r:Q::of(all)-r;};
  std::size_t i=0;
  if(apart)for(;i<n;i+=4){
   const Quad a=Quad::load(left+i),b=Quad::load(right+i),peak=Quad::max(a,b);
   const Twin g=wanted(Twin{a+(peak-a)*link,b+(peak-b)*link});Quad::interleave(in+4*i,a,b,g.a,g.b);
  }
  for(;i+4<n;i+=8){
   const Quad a=Quad::load(left+i),b=Quad::load(right+i),c=Quad::load(left+i+4),d=Quad::load(right+i+4);
   const Twin g=wanted(Twin{Quad::max(a,b),Quad::max(c,d)});Quad::interleave(in+4*i,a,b,g.a,g.a);Quad::interleave(in+4*i+16,c,d,g.b,g.b);
  }
  if(i<n){const Quad a=Quad::load(left+i),b=Quad::load(right+i),g=wanted(Quad::max(a,b));Quad::interleave(in+4*i,a,b,g,g);}
 }
 // Without its sidechain the stage does nothing; in one piece with the band it is the static filter.
 void rest(double* l,double* r,std::size_t n) noexcept {
  if(!whole_)reset();
  else{
   d1_.reset();d2_.reset();reference_.reset();followers_.reset();rms_.reset();restart(0);envelope_=0;telemetry_={};telemetry_.effectiveThresholdDb=config_.thresholdDb;
   DynamicFilter::Path path,path2;
   for(std::size_t at=0;at<n;){
    if(!countdown_){aim();countdown_=controlPeriod;}
    const std::size_t m=std::min<std::size_t>(n-at,countdown_);
    lay(path,path2,m);at+=m;
   }
   filter(path,path2,l,r,n);
  }
  telemetry_.externalMissing=true;
 }
 static double decibels(double level) noexcept {return 20*std::log10(std::max(level,1e-15));}
 void tick() noexcept {
  envelope_=std::max(followers_.level(0),followers_.level(1));
  double threshold=config_.thresholdDb;
  ready_=true;
  if(config_.autoThreshold){
   auto reference=reference_.update(decibels(envelope_),autoTiming_);ready_=reference.has_value();
   if(reference)threshold=std::clamp(*reference+(above()?dynamic_parameters::autoMarginDb:-dynamic_parameters::autoMarginDb),dynamics_parameters::thresholdMin,dynamics_parameters::thresholdMax);
  }
  telemetry_.effectiveThresholdDb=threshold;lawAt(threshold);
 }
 void aim() noexcept {
  appliedDb_=movingGain();filter_.aim(table_,appliedDb_);
  if(!independent())return;
  appliedDb2_=movingGain(1);filter2_.aim(table_,appliedDb2_);
  if(std::abs(appliedDb2_)>std::abs(appliedDb_))appliedDb_=appliedDb2_;
 }
 void lay(DynamicFilter::Path& left,DynamicFilter::Path& right,std::size_t n) noexcept {
  const std::size_t until=countdown_%DynamicFilter::stride;
  filter_.lay(table_,left,until,n);if(independent())filter2_.lay(table_,right,until,n);
  countdown_-=static_cast<unsigned>(n);
 }
 void filter(DynamicFilter::Path& path,DynamicFilter::Path& path2,double* l,double* r,std::size_t n) noexcept {
  switch(config_.placement){
  case Placement::Stereo:if(independent())DynamicFilter::process(filter_,filter2_,path,path2,l,r);else filter_.process(path,l,r);break;
  case Placement::Left:filter_.process(path,l);break;
  case Placement::Right:filter_.process(path,r);break;
  case Placement::Mid:case Placement::Side:{
   const bool mid=config_.placement==Placement::Mid;Block part,moved;
   for(std::size_t i=0;i<n;++i){const auto ms=midSide(l[i],r[i]);part[i]=moved[i]=mid?ms.mid:ms.side;}
   filter_.process(path,moved.data());
   for(std::size_t i=0;i<n;++i){const double d=moved[i]-part[i];l[i]+=d;r[i]+=mid?d:-d;}
   break;}
  }
 }
public:
 std::array<double,2> listenStereo()const noexcept {
  if(!config_.enabled||telemetry_.externalMissing)return {};
  const double a=telemetry_.listenLeft,b=telemetry_.listenRight;
  switch(config_.placement){case Placement::Stereo:return {a,b};case Placement::Left:return {a,0};case Placement::Right:return {0,a};case Placement::Mid:return {a,a};case Placement::Side:return {a,-a};}return {};
 }
 // The moving gain gd the filter is heading for, updated every controlPeriod samples.
 double appliedGainDb() const noexcept {return appliedDb_;}
 DynamicTelemetry snapshot() const noexcept {auto t=telemetry_;if(envelope_>0)t.detectorDb=decibels(envelope_);t.appliedGainDb=appliedDb_;return t;}
};
}


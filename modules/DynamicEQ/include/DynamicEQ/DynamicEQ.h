#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <DynamicEQ/DynamicShape.h>
#include <DynamicsGainComputer/DynamicsGainComputer.h>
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
 DynamicsMode mode=DynamicsMode::CompressAbove;DetectorMode detector=DetectorMode::Peak;DetectorSource source=DetectorSource::Internal;TriggerMode trigger=TriggerMode::BandLinked;bool enabled=false;bool autoThreshold=false;bool autoTiming=envelope_parameters::autoTimingDefault;
};
// The config that runs behind `band`: staticGainDb is the gain that band's filter has after Gain Scale, 0 without an
// enabled band of the same type. A type without a dynamic form stays stored as it is and does not run.
inline DynamicConfig behindBand(DynamicConfig c,const std::optional<BandConfig>& band,double scale) noexcept {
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
 static constexpr unsigned controlPeriod=16,group=controlPeriod/DynamicFilter::steps;
 static constexpr double restDb=1e-6;
 DynamicTable table_{};DynamicFilter filter_{};SidechainDetector d1_,d2_;EnvelopeFollower ballistics_;DynamicConfig config_{};DynamicTelemetry telemetry_{};
 unsigned countdown_=0;
 ProgramReference reference_;ProgramReferenceTiming autoTiming_{};
 double state_=0,sustained_=0,appliedDb_=0;
 // Levels beyond which the law needs no logarithm: no reduction on the near side of the knee, the full Range past `full_`.
 double boundsFor_=std::numeric_limits<double>::quiet_NaN(),none_=0,full_=0;bool ready_=true;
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
 void bounds(double thresholdDb) noexcept {
  if(thresholdDb==boundsFor_)return;
  boundsFor_=thresholdDb;
  const double slope=above()?1.-1./config_.ratio:config_.ratio-1.,half=config_.kneeDb*.5,side=above()?1.:-1.;
  const auto level=[&](double over){return std::pow(10.,(thresholdDb+side*over)/20);};
  if(!(slope>0)){none_=above()?std::numeric_limits<double>::infinity():0.;full_=above()?std::numeric_limits<double>::infinity():-1.;return;}
  const double over=range()/slope;
  none_=level(-half);full_=level(over>=half?over:std::sqrt(2*config_.kneeDb*over)-half);
 }
 double reduction(double level) const noexcept {
  if(above()?level<=none_:level>=none_)return 0;
  if(above()?level>=full_:level<=full_)return range();
  const auto db=dynamicGainDb(20*std::log10(std::max(level,1e-15)),boundsFor_,config_.ratio,config_.kneeDb,range(),config_.mode);
  return db?-*db:0.;
 }
 // The smoothed gain reduction, 0 to the Range.
 double smoothed() const noexcept {const double v=std::max(state_,sustained_);return std::clamp(above()?v:range()-v,0.,range());}
 void restart(double reductionDb) noexcept {state_=above()?reductionDb:range()-reductionDb;sustained_=0;}
 double movingGain() const noexcept {const double v=smoothed();return v<restDb?0.:std::copysign(v,config_.rangeDb);}
public:
 // The exact change at a given moving gain, for the response graph (control thread). The filter that process() runs
 // blends designs along the Range and stays close to it.
 static std::optional<DynamicShape> shape(double fs,const DynamicConfig& c,double gainDb) noexcept {
  if(!c.enabled)return DynamicShape{};
  if(!std::isfinite(gainDb)||!std::isfinite(c.staticGainDb))return {};
  const auto base=dynamicBand(fs,c.type,c.frequency,c.q,c.staticGainDb);if(!base)return {};
  return dynamicShape(fs,c.type,c.frequency,c.q,c.staticGainDb,gainDb,*base);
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
  if(!fresh.d1_.configure(fs,c.highPassHz,c.lowPassHz,c.attackMs,c.releaseMs,c.detector,linked,c.autoTiming)||!fresh.d2_.configure(fs,c.highPassHz,c.lowPassHz,c.attackMs,c.releaseMs,c.detector,linked,c.autoTiming)||
   !fresh.ballistics_.configure(fs,c.attackMs,c.releaseMs,DetectorMode::Peak,c.autoTiming))return false;
  if(c.enabled){
   if(!fresh.table_.design(fs,c.type,c.frequency,c.q,c.staticGainDb,c.rangeDb))return false;
   fresh.restart(0);fresh.filter_.jump(fresh.table_,0);
  }
  *this=fresh;return true;
 }
 void reset() noexcept {d1_.reset();d2_.reset();filter_.reset();if(config_.enabled)filter_.jump(table_,0);restart(0);appliedDb_=0;telemetry_={};telemetry_.effectiveThresholdDb=config_.thresholdDb;countdown_=0;boundsFor_=std::numeric_limits<double>::quiet_NaN();ready_=true;reference_.reset();}
 // Audio owner. An edited band continues from the running one: level, gain and, where the signal path is the same, the
 // filter histories. A band that was off has no usable state and starts fresh.
 void adoptState(const DynamicEQ& from) noexcept {
  if(!config_.enabled||!from.config_.enabled)return;
  const bool samePlacement=config_.placement==from.config_.placement,sameSignal=samePlacement&&config_.source==from.config_.source,sameBand=config_.type==from.config_.type&&sharesHistory(from.config_.frequency,config_.frequency);
  if(samePlacement){d1_.adoptState(from.d1_,sameSignal,sameBand);d2_.adoptState(from.d2_,sameSignal,sameBand);}
  else{const auto& louder=from.d1_.level()>=from.d2_.level()?from.d1_:from.d2_;d1_.adoptState(louder,false,false);d2_.adoptState(louder,false,false);}
  if(config_.mode==from.config_.mode&&range()==from.range()){state_=from.state_;sustained_=from.sustained_;if(!ballistics_.automatic())EnvelopeFollower::foldStages(state_,sustained_);}
  else restart(std::min(from.smoothed(),range()));
  if(samePlacement&&sameBand)filter_.adoptState(from.filter_);
  appliedDb_=movingGain();filter_.jump(table_,appliedDb_);
  if(config_.autoThreshold&&from.config_.autoThreshold)reference_=from.reference_;
  countdown_=0;telemetry_=from.telemetry_;telemetry_.listenLeft=telemetry_.listenRight=0;   // the next sample derives threshold and bounds
 }
 const DynamicConfig& config()const noexcept{return config_;}
 bool enabled() const noexcept {return config_.enabled;}
 // Internal samples are passed explicitly (e.g. pre-EQ). External samples are an optional host-independent bus.
 // Coefficients come from the prepared table. Configuration requires stopped processing.
 void process(double& l,double& r,double internalL,double internalR,const double* externalL=nullptr,const double* externalR=nullptr) noexcept {
  if(!config_.enabled)return;
  if(!std::isfinite(l)||!std::isfinite(r)){reset();l=r=0;return;}
  if(config_.source==DetectorSource::External&&(!externalL||!externalR)){reset();telemetry_.externalMissing=true;return;}
  telemetry_.externalMissing=false;
  double a=config_.source==DetectorSource::External?*externalL:internalL,b=config_.source==DetectorSource::External?*externalR:internalR;
  selectComponents(config_.placement,a,b);
  const bool stereo=config_.placement==Placement::Stereo;
  const auto v1=d1_.processDetailed(a);const auto v2=stereo?d2_.processDetailed(b):DetectorSample{0,0,0};
  telemetry_.listenLeft=v1.filtered;telemetry_.listenRight=v2.filtered;
  const bool tick=countdown_==0;
  if(tick){
   telemetry_.detectorDb=20*std::log10(std::max(std::max(v1.envelope,v2.envelope),1e-15));
   double threshold=config_.thresholdDb;
   ready_=true;
   if(config_.autoThreshold){
    auto reference=reference_.update(telemetry_.detectorDb,autoTiming_);ready_=reference.has_value();
    if(reference)threshold=std::clamp(*reference+(above()?dynamic_parameters::autoMarginDb:-dynamic_parameters::autoMarginDb),dynamics_parameters::thresholdMin,dynamics_parameters::thresholdMax);
   }
   telemetry_.effectiveThresholdDb=threshold;bounds(threshold);
  }
  const double wanted=ready_?reduction(std::max(v1.level,v2.level)):0.;
  ballistics_.processMagnitude(above()?wanted:range()-wanted,state_,sustained_);
  if(tick){appliedDb_=movingGain();filter_.aim(table_,appliedDb_);countdown_=controlPeriod;}
  if(--countdown_%group==group-1)filter_.step();
  switch(config_.placement){
  case Placement::Stereo:l=filter_.process(0,l);r=filter_.process(1,r);break;
  case Placement::Left:l=filter_.process(0,l);break;
  case Placement::Right:r=filter_.process(0,r);break;
  case Placement::Mid:{const double m=midSide(l,r).mid,d=filter_.process(0,m)-m;l+=d;r+=d;break;}
  case Placement::Side:{const double s=midSide(l,r).side,d=filter_.process(0,s)-s;l+=d;r-=d;break;}
  }
 }
 std::array<double,2> listenStereo()const noexcept {
  if(!config_.enabled||telemetry_.externalMissing)return {};
  const double a=telemetry_.listenLeft,b=telemetry_.listenRight;
  switch(config_.placement){case Placement::Stereo:return {a,b};case Placement::Left:return {a,0};case Placement::Right:return {0,a};case Placement::Mid:return {a,a};case Placement::Side:return {a,-a};}return {};
 }
 // The moving gain gd the filter is heading for, updated every controlPeriod samples.
 double appliedGainDb() const noexcept {return appliedDb_;}
 DynamicTelemetry snapshot() const noexcept {auto t=telemetry_;t.appliedGainDb=appliedDb_;return t;}
};
}


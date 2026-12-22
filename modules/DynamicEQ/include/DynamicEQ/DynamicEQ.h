#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <LowCutFilter/LowCutFilter.h>
#include <HighCutFilter/HighCutFilter.h>
#include <DynamicsGainComputer/DynamicsGainComputer.h>
#include <SidechainDetector/SidechainDetector.h>
#include <ParameterSmoother/ParameterSmoother.h>
#include <DynamicEQ/ParameterContract.h>
#include <EnvelopeFollower/LevelReference.h>
#include <algorithm>
namespace synthyboy::dsp {
struct DynamicConfig {
 FilterType type=FilterType::Bell;Placement placement=Placement::Stereo;
 double frequency=eq_parameters::frequencyDefault,q=eq_parameters::qDefault;
 double rangeDb=dynamic_parameters::rangeDefault,thresholdDb=dynamics_parameters::thresholdDefault,ratio=dynamics_parameters::ratioDefault,kneeDb=dynamics_parameters::kneeDefault;
 double attackMs=envelope_parameters::attackDefault,releaseMs=envelope_parameters::releaseDefault,highPassHz=0,lowPassHz=0;
 DynamicsMode mode=DynamicsMode::CompressAbove;DetectorMode detector=DetectorMode::Peak;DetectorSource source=DetectorSource::Internal;TriggerMode trigger=TriggerMode::BandLinked;bool enabled=false;bool autoThreshold=false;bool autoTiming=envelope_parameters::autoTimingDefault;
};
struct DynamicTelemetry {double detectorDb=-300,appliedGainDb=0,listenLeft=0,listenRight=0;bool externalMissing=false;double effectiveThresholdDb=dynamics_parameters::thresholdDefault;};
class DynamicEQ {
 // A fixed-pole unity-peak BPF (Bell) or complementary one-pole shelf correction path.
 RoutedBiquad correction_;SidechainDetector d1_,d2_;DynamicConfig config_{};ParameterSmoother delta_;DynamicTelemetry telemetry_{};
 static constexpr unsigned controlPeriod=16;unsigned countdown_=0;
 LevelReference reference_;double autoAlpha_=0;
 static bool between(double x,double lo,double hi) noexcept {return std::isfinite(x)&&x>=lo&&x<=hi;}
public:
 // Shared correction design for audio and control-owned response sampling.
 static std::optional<BiquadCoefficients> correctionCoefficients(double fs,const DynamicConfig& c) noexcept {
  if(c.type==FilterType::Bell)return bandPass(fs,c.frequency,c.q);
  if(c.type!=FilterType::LowShelf&&c.type!=FilterType::HighShelf)return {};
  if(!validFrequency(fs,c.frequency))return {};
  return c.type==FilterType::LowShelf?firstOrderHighCut(fs,c.frequency):firstOrderLowCut(fs,c.frequency);
 }
 // Frozen-gain transfer of the exact correction path used by process().
 static std::optional<std::complex<double>> frozenResponse(double fs,const DynamicConfig& c,double frequency,double gainDb) noexcept {
  if(!c.enabled)return std::complex<double>{1};
  if(!std::isfinite(frequency)||frequency<0||frequency>fs*.5||!std::isfinite(gainDb))return {};
  auto coeff=correctionCoefficients(fs,c);if(!coeff)return {};
  return 1.+(std::pow(10.,gainDb/20)-1.)*coeff->response(2*pi*frequency/fs);
 }
 bool configure(double fs,const DynamicConfig& c) noexcept {
  using namespace dynamics_parameters;
  if(!validFrequency(fs,c.frequency)||!between(c.frequency,eq_parameters::frequencyMin,eq_parameters::frequencyMax)||!between(c.q,eq_parameters::qMin,eq_parameters::qMax)||
   !between(c.rangeDb,dynamic_parameters::rangeMin,dynamic_parameters::rangeMax)||!between(c.thresholdDb,thresholdMin,thresholdMax)||!between(c.ratio,ratioMin,ratioMax)||!between(c.kneeDb,kneeMin,kneeMax)||
   !between(c.attackMs,envelope_parameters::attackMin,envelope_parameters::attackMax)||!between(c.releaseMs,envelope_parameters::releaseMin,envelope_parameters::releaseMax)||
   (c.source!=DetectorSource::Internal&&c.source!=DetectorSource::External)||(c.trigger!=TriggerMode::Free&&c.trigger!=TriggerMode::BandLinked)||
   (c.mode!=DynamicsMode::CompressAbove&&c.mode!=DynamicsMode::ExpandBelow))return false;
  auto coeff=correctionCoefficients(fs,c);if(!coeff)return false;
  DynamicEQ fresh;fresh.config_=c;fresh.telemetry_.effectiveThresholdDb=c.thresholdDb;
  auto alpha=exponentialMeanCoefficient(fs/controlPeriod,dynamic_parameters::autoTrackingMs);if(!alpha)return false;fresh.autoAlpha_=*alpha;
  auto linked=c.trigger==TriggerMode::BandLinked?coeff:std::optional<BiquadCoefficients>{};
  if(!fresh.correction_.configure(*coeff,c.placement)||!fresh.d1_.configure(fs,c.highPassHz,c.lowPassHz,c.attackMs,c.releaseMs,c.detector,linked,c.autoTiming)||!fresh.d2_.configure(fs,c.highPassHz,c.lowPassHz,c.attackMs,c.releaseMs,c.detector,linked,c.autoTiming))return false;
  *this=fresh;return true;
 }
 void reset() noexcept {correction_.reset();d1_.reset();d2_.reset();delta_.reset(0);telemetry_={};telemetry_.effectiveThresholdDb=config_.thresholdDb;countdown_=0;appliedDelta_=0;reference_.reset();}
 const DynamicConfig& config()const noexcept{return config_;}
 bool enabled() const noexcept {return config_.enabled;}
 // Internal samples are passed explicitly (e.g. pre-EQ). External samples are an optional host-independent bus.
 // No gain computation changes filter poles. Configuration requires stopped processing.
 void process(double& l,double& r,double internalL,double internalR,const double* externalL=nullptr,const double* externalR=nullptr) noexcept {
  if(!config_.enabled)return;
  if(!std::isfinite(l)||!std::isfinite(r)){reset();l=r=0;return;}
  if(config_.source==DetectorSource::External&&(!externalL||!externalR)){reset();telemetry_.externalMissing=true;return;}
  telemetry_.externalMissing=false;
  double a=config_.source==DetectorSource::External?*externalL:internalL,b=config_.source==DetectorSource::External?*externalR:internalR;
  selectComponents(config_.placement,a,b);
  const auto v1=d1_.processDetailed(a);const auto v2=config_.placement==Placement::Stereo?d2_.processDetailed(b):DetectorSample{0,0};
  telemetry_.listenLeft=v1.filtered;telemetry_.listenRight=v2.filtered;
  if(countdown_==0){const double level=std::max(v1.level,v2.level);
   telemetry_.detectorDb=20*std::log10(std::max(level,1e-15));
   double threshold=config_.thresholdDb;
   bool ready=true;
   if(config_.autoThreshold){
    auto reference=reference_.update(telemetry_.detectorDb,autoAlpha_,dynamic_parameters::autoSilenceDb);ready=reference.has_value();
    if(reference)threshold=std::clamp(*reference+(config_.mode==DynamicsMode::CompressAbove?dynamic_parameters::autoMarginDb:-dynamic_parameters::autoMarginDb),dynamics_parameters::thresholdMin,dynamics_parameters::thresholdMax);
   }
   telemetry_.effectiveThresholdDb=threshold;
   const auto db=!ready?std::optional<double>{0.}:signedDynamicGainDb(telemetry_.detectorDb,threshold,config_.ratio,config_.kneeDb,config_.rangeDb,config_.mode);
   delta_.setTarget(db?std::pow(10.,*db/20)-1:0.,controlPeriod);countdown_=controlPeriod;
  }
  --countdown_;const double d=delta_.next();
  double x=l,y=r;correction_.processSelected(x,y);l+=d*x;r+=d*y;
  // Applied gain telemetry is evaluated on demand below, avoiding a log per sample.
  appliedDelta_=d;
 }
 std::array<double,2> listenStereo()const noexcept {
  if(!config_.enabled||telemetry_.externalMissing)return {};
  const double a=telemetry_.listenLeft,b=telemetry_.listenRight;
  switch(config_.placement){case Placement::Stereo:return {a,b};case Placement::Left:return {a,0};case Placement::Right:return {0,a};case Placement::Mid:return {a,a};case Placement::Side:return {a,-a};}return {};
 }
 double appliedGainDb() const noexcept {return 20*std::log10(std::max(1+appliedDelta_,1e-15));}
 DynamicTelemetry snapshot() const noexcept {auto t=telemetry_;t.appliedGainDb=appliedGainDb();return t;}
private: double appliedDelta_=0;
};
}


#pragma once
#include <LowCutFilter/LowCutFilter.h>
#include <HighCutFilter/HighCutFilter.h>
#include <EnvelopeFollower/EnvelopeFollower.h>
namespace synthyboy::dsp {
// level: before attack and release (what a gain law reads). envelope: with them (what a meter or a reference reads).
struct DetectorSample {double filtered,level,envelope;};
enum class DetectorSource {Internal,External};
enum class TriggerMode {BandLinked,Free};
class SidechainDetector {Biquad band_,hp_,lp_;EnvelopeFollower env_;bool linked_=false;double high_=0,low_=0;   // cutoffs in Hz, 0 = off
public:
 bool configure(double fs,double hp,double lp,double attack,double release,DetectorMode detector=DetectorMode::Peak,std::optional<BiquadCoefficients> band={},bool autoTiming=envelope_parameters::autoTimingDefault) noexcept {
  if(!std::isfinite(fs)||fs<=0||!std::isfinite(hp)||!std::isfinite(lp)||hp<0||lp<0)return false;   // the two cuts are independent: in any order both stay in the path
  SidechainDetector fresh;fresh.high_=hp;fresh.low_=lp;fresh.linked_=band.has_value();
  if(band&&!fresh.band_.configure(*band))return false;
  if(fresh.high_>0){auto c=lowCut(fs,hp,.7071067811865476);if(!c||!fresh.hp_.configure(*c))return false;}
  if(fresh.low_>0){auto c=highCut(fs,lp,.7071067811865476);if(!c||!fresh.lp_.configure(*c))return false;}
  if(!fresh.env_.configure(fs,attack,release,detector,autoTiming))return false;
  *this=fresh;return true;
 }
 // Continue with the running level. Filter histories are kept when the same signal passes nearly the same filter.
 void adoptState(const SidechainDetector& from,bool sameSignal,bool sameBand) noexcept {
  env_.adoptState(from.env_);if(!sameSignal)return;
  if(linked_==from.linked_&&sameBand)band_.adoptState(from.band_);
  if(sharesHistory(from.high_,high_))hp_.adoptState(from.hp_);
  if(sharesHistory(from.low_,low_))lp_.adoptState(from.lp_);
 }
 double level() const noexcept {return env_.level();}
 void reset() noexcept {band_.reset();hp_.reset();lp_.reset();env_.reset();}
 DetectorSample processDetailed(double x) noexcept {if(!std::isfinite(x)){reset();return {0,0,0};}if(linked_)x=band_.process(x);if(high_>0)x=hp_.process(x);if(low_>0)x=lp_.process(x);double level;const double envelope=env_.process(x,level);return {x,level,envelope};}
 double process(double x) noexcept {return processDetailed(x).envelope;}
};
}

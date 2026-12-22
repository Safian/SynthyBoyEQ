#pragma once
#include <LowCutFilter/LowCutFilter.h>
#include <HighCutFilter/HighCutFilter.h>
#include <EnvelopeFollower/EnvelopeFollower.h>
namespace synthyboy::dsp {
struct DetectorSample {double filtered,level;};
enum class DetectorSource {Internal,External};
enum class TriggerMode {BandLinked,Free};
class SidechainDetector {Biquad band_,hp_,lp_;EnvelopeFollower env_;bool linked_=false,high_=false,low_=false;
public:
 bool configure(double fs,double hp,double lp,double attack,double release,DetectorMode detector=DetectorMode::Peak,std::optional<BiquadCoefficients> band={},bool autoTiming=envelope_parameters::autoTimingDefault) noexcept {
  if(!std::isfinite(fs)||fs<=0||!std::isfinite(hp)||!std::isfinite(lp)||hp<0||lp<0||(hp>0&&lp>0&&hp>=lp))return false;
  SidechainDetector fresh;fresh.high_=hp>0;fresh.low_=lp>0;fresh.linked_=band.has_value();
  if(band&&!fresh.band_.configure(*band))return false;
  if(fresh.high_){auto c=lowCut(fs,hp,.7071067811865476);if(!c||!fresh.hp_.configure(*c))return false;}
  if(fresh.low_){auto c=highCut(fs,lp,.7071067811865476);if(!c||!fresh.lp_.configure(*c))return false;}
  if(!fresh.env_.configure(fs,attack,release,detector,autoTiming))return false;
  *this=fresh;return true;
 }
 void reset() noexcept {band_.reset();hp_.reset();lp_.reset();env_.reset();}
 DetectorSample processDetailed(double x) noexcept {if(!std::isfinite(x)){reset();return {0,0};}if(linked_)x=band_.process(x);if(high_)x=hp_.process(x);if(low_)x=lp_.process(x);return {x,env_.process(x)};}
 double process(double x) noexcept {return processDetailed(x).level;}
};
}

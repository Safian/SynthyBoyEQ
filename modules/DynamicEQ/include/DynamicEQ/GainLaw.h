#pragma once
#include <DynamicsGainComputer/DynamicsGainComputer.h>
#include <EnvelopeFollower/Quad.h>
namespace synthyboy::dsp {
// dynamicGainDb without branches, four or eight levels at once and with the opposite sign: the reduction in dB for a level as magnitude.
// The knee is the parabola over the part of it that lies below the level, and the line goes on behind it. Within 2e-5 dB of level.
class GainLaw {
 float toDb_=0,offset_=0,knee_=0,curve_=0,slope_=0,range_=0;
public:
 static constexpr float least=1e-15f,most=1e18f;
 GainLaw()=default;
 GainLaw(double thresholdDb,double ratio,double kneeDb,double rangeDb,DynamicsMode mode) noexcept {
  const bool above=mode==DynamicsMode::CompressAbove;const double db=20/std::log(10.);
  toDb_=float(above?db:-db);offset_=float(kneeDb*.5+(above?-thresholdDb:thresholdDb));knee_=float(kneeDb);
  curve_=kneeDb>0?float(1/(2*kneeDb)):0.f;slope_=float(above?1-1/ratio:ratio-1);range_=float(rangeDb);
 }
 // Q is a Quad or a Twin.
 template<class Q> Q operator()(Q level) const noexcept {
  const Q zero=Q::of(0),knee=Q::of(knee_);
  const Q over=scaledLog(Q::max(level,Q::of(least)),toDb_,offset_);
  const Q bent=Q::min(Q::max(over,zero),knee),line=Q::max(over-knee,zero);
  return Q::min(Q::add(line,bent*bent,Q::of(curve_))*Q::of(slope_),Q::of(range_));
 }
};
}

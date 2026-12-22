#pragma once
#include <cmath>
#include <limits>
#include <EnvelopeFollower/ParameterContract.h>
namespace synthyboy::dsp {
enum class DetectorMode {Peak,RMS};
class EnvelopeFollower {double a_=0,r_=0,fast_=0,slow_=0,y_=0;bool automatic_=false;DetectorMode mode_=DetectorMode::Peak;
 double advance(double magnitude,double& state) const noexcept {
  double c=magnitude>state?a_:r_;
  if(automatic_){
   if(magnitude>state&&magnitude/envelope_parameters::autoRiseRatio>state)c=fast_;
   else if(magnitude<state&&magnitude<state*envelope_parameters::autoFallRatio)c=slow_;
  }
  state=c*state+(1-c)*magnitude;
  if(!std::isfinite(state)||state<1e-300)state=0;
  return state;
 }
public:
 bool configure(double fs,double attackMs,double releaseMs,DetectorMode mode=DetectorMode::Peak,bool automatic=envelope_parameters::autoTimingDefault) noexcept {if(!std::isfinite(fs)||fs<=0||!std::isfinite(attackMs)||!std::isfinite(releaseMs)||attackMs<0||releaseMs<0||(mode!=DetectorMode::Peak&&mode!=DetectorMode::RMS))return false;auto coeff=[fs](double t){return t==0?0:std::exp(-1000/(fs*t));};a_=coeff(attackMs);r_=coeff(releaseMs);fast_=coeff(attackMs*envelope_parameters::autoAttackFactor);slow_=coeff(releaseMs*envelope_parameters::autoReleaseFactor);automatic_=automatic;if(mode_!=mode)y_=0;mode_=mode;return true;}
 // Apply coefficients prepared by the control owner without losing the running envelope.
 void applyPrepared(const EnvelopeFollower& prepared) noexcept {if(mode_!=prepared.mode_)y_=0;a_=prepared.a_;r_=prepared.r_;fast_=prepared.fast_;slow_=prepared.slow_;automatic_=prepared.automatic_;mode_=prepared.mode_;}
 void reset() noexcept {y_=0;}
 double process(double x) noexcept {
  if(!std::isfinite(x)){reset();return 0;}x=std::abs(x);
  if(mode_==DetectorMode::RMS){if(x>std::sqrt(std::numeric_limits<double>::max())*.5){reset();return 0;}x*=x;}
  advance(x,y_);
  return mode_==DetectorMode::RMS?std::sqrt(y_):y_;
 }
 // Share peak coefficients across a bank of independent nonnegative magnitudes.
 double processMagnitude(double magnitude,double& state) const noexcept {
  if(!std::isfinite(magnitude)){state=0;return 0;}
  return advance(magnitude,state);
 }
};
}

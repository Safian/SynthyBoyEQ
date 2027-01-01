#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <EnvelopeFollower/ParameterContract.h>
namespace synthyboy::dsp {
enum class DetectorMode {Peak,RMS};
// Automatic timing releases in two stages, as program-dependent compressors do. The first stage follows the signal with
// the Release time. The second one averages the input with a longer time, so only a sustained level fills it, and the
// output is the larger of the two: a short hit recovers with Release, a sustained level with the longer time. The input
// counts at strongRiseRatio times its value, at most the first stage, so the dips of a waveform do not empty the average.
// RMS is the root of a mean square with a window of its own (rmsWindowMs); attack and release act on that reading, so a
// steady signal reads the same with every timing.
class EnvelopeFollower {double a_=0,r_=0,fast_=0,slow_=0,y_=0,sustained_=0,window_=0,square_=0;bool automatic_=false;DetectorMode mode_=DetectorMode::Peak;
 static double finite(double v) noexcept {return !std::isfinite(v)||v<1e-300?0:v;}
 // For blends of finite levels, which cannot overflow: one comparison, false for NaN too.
 static double settled(double v) noexcept {return v>=1e-300?v:0;}
 double advance(double magnitude,double& state,double& sustained) const noexcept {
  if(!automatic_){const double c=magnitude>state?a_:r_;return state=settled(c*state+(1-c)*magnitude);}
  const double level=std::max(state,sustained);
  if(magnitude>level){const double c=magnitude>level*envelope_parameters::autoRiseRatio?fast_:a_;state=c*level+(1-c)*magnitude;}
  else state=r_*state+(1-r_)*magnitude;
  state=settled(state);sustained=settled(slow_*sustained+(1-slow_)*std::min(state,envelope_parameters::autoRiseRatio*magnitude));
  return std::max(state,sustained);
 }
 double state() const noexcept {return std::max(y_,sustained_);}
public:
 bool configure(double fs,double attackMs,double releaseMs,DetectorMode mode=DetectorMode::Peak,bool automatic=envelope_parameters::autoTimingDefault) noexcept {if(!std::isfinite(fs)||fs<=0||!std::isfinite(attackMs)||!std::isfinite(releaseMs)||attackMs<0||releaseMs<0||(mode!=DetectorMode::Peak&&mode!=DetectorMode::RMS))return false;auto coeff=[fs](double t){return t==0?0:std::exp(-1000/(fs*t));};window_=coeff(envelope_parameters::rmsWindowMs);a_=coeff(attackMs);r_=coeff(releaseMs);fast_=coeff(attackMs*envelope_parameters::autoAttackFactor);slow_=coeff(releaseMs*envelope_parameters::autoReleaseFactor);if(mode_!=mode)reset();if(automatic_!=automatic)foldStages(y_,sustained_);automatic_=automatic;mode_=mode;return true;}
 bool automatic() const noexcept {return automatic_;}
 // The part of the way to its input that each coefficient takes per sample (for EnvelopeBank).
 struct Steps {double attack,release,fast,slow,window;};
 Steps steps() const noexcept {return {1-a_,1-r_,1-fast_,1-slow_,1-window_};}
 // Manual timing has one stage. A change of the timing mode continues from the larger one.
 static void foldStages(double& state,double& sustained) noexcept {state=std::max(state,sustained);sustained=0;}
 // Apply coefficients prepared by the control owner without losing the running envelope.
 void applyPrepared(const EnvelopeFollower& prepared) noexcept {if(mode_!=prepared.mode_)reset();if(automatic_!=prepared.automatic_)foldStages(y_,sustained_);window_=prepared.window_;a_=prepared.a_;r_=prepared.r_;fast_=prepared.fast_;slow_=prepared.slow_;automatic_=prepared.automatic_;mode_=prepared.mode_;}
 void reset() noexcept {y_=sustained_=square_=0;}
 // Continue from another follower's level.
 double level() const noexcept {return state();}
 void adoptState(const EnvelopeFollower& from) noexcept {
  y_=from.y_;sustained_=from.sustained_;square_=from.mode_==DetectorMode::RMS?from.square_:finite(from.state()*from.state());
  if(automatic_!=from.automatic_)foldStages(y_,sustained_);
 }
 // `input` receives the level before attack and release: |x| for Peak, the windowed RMS for RMS.
 double process(double x,double& input) noexcept {
  input=0;if(!std::isfinite(x)){reset();return 0;}x=std::abs(x);
  if(mode_==DetectorMode::RMS){if(x>std::sqrt(std::numeric_limits<double>::max())*.5){reset();return 0;}square_=finite(window_*square_+(1-window_)*x*x);x=std::sqrt(square_);}
  input=x;return advance(x,y_,sustained_);
 }
 double process(double x) noexcept {double input;return process(x,input);}
 // Share peak coefficients across a bank of independent nonnegative magnitudes. Manual timing leaves `sustained` alone.
 double processMagnitude(double magnitude,double& state,double& sustained) const noexcept {
  if(!std::isfinite(magnitude)){state=sustained=0;return 0;}
  return advance(magnitude,state,sustained);
 }
};
}

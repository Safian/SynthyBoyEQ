#pragma once
#include <LookaheadBuffer/LookaheadBuffer.h>
#include <Limiter/ParameterContract.h>
#include <array>
#include <cmath>
#include <limits>
#include <algorithm>
#include <stdexcept>
#include <vector>
#include <optional>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace synthyboy::dsp {
enum class LimiterMode {SamplePeak,TruePeak};
struct LimiterConfig {bool enabled=false;double thresholdDb=limiter_parameters::thresholdDefault,ceilingDb=limiter_parameters::ceilingDefault,releaseMs=limiter_parameters::releaseDefault,lookaheadMs=limiter_parameters::lookaheadDefault,channelLink=limiter_parameters::linkDefault;LimiterMode mode=LimiterMode::SamplePeak;};
struct LimiterReading {double leftReductionDb=0,rightReductionDb=0;};
class SlidingPeak {
 std::size_t length_,leaves_=1,index_=0;std::vector<double> tree_;
public:
 explicit SlidingPeak(std::size_t length):length_(length){if(!length||length>65536)throw std::invalid_argument("peak window");while(leaves_<length)leaves_*=2;tree_.resize(2*leaves_);}
 void reset()noexcept{std::fill(tree_.begin(),tree_.end(),0.);index_=0;}
 double push(double x)noexcept{std::size_t i=leaves_+index_;index_=(index_+1)%length_;tree_[i]=std::abs(x);while(i>1){i/=2;tree_[i]=std::max(tree_[2*i],tree_[2*i+1]);}return tree_[1];}
};
// Finite windowed-sinc reconstruction model. The absolute bound is used
// instead of the interpolated peak because time-varying gain can undo cancellation.
class TruePeakInterpolator {
public:
 static constexpr std::size_t taps=33, phases=8, support=taps-1;
 struct Reading {double peak=0,bound=0;};
private:
 using Phase=std::array<double,taps>;
 std::array<Phase,phases-1> h_{},absH_{};
 std::array<double,2*taps> history_{},absHistory_{};
 static constexpr std::size_t paddedTaps=36;
 std::array<std::array<float,paddedTaps>,phases-1> absH32_{};
 std::array<float,2*taps+4> absHistory32_{};
 std::size_t pos_=0;
 double maxAbsSum_=1.;
public:
 TruePeakInterpolator() noexcept {
  constexpr double pi=3.14159265358979323846;
  for(std::size_t p=1;p<phases;++p){
   auto& phase=h_[p-1];double sum=0;for(std::size_t j=0;j<taps;++j){const double x=static_cast<double>(j)-static_cast<double>(taps/2)+static_cast<double>(p)/phases;
   const double w=.42-.5*std::cos(2*pi*j/(taps-1))+.08*std::cos(4*pi*j/(taps-1));
   phase[j]=w*(std::abs(x)<1e-14?1:std::sin(pi*x)/(pi*x));sum+=phase[j];}
   double absSum=0;
   auto& absPhase=absH_[p-1];
   for(std::size_t j=0;j<taps;++j){
    phase[j]/=sum;
    absPhase[j]=std::abs(phase[j]);
    absSum+=absPhase[j];
   }
   for(std::size_t j=0;j<taps;++j)absH32_[p-1][j]=static_cast<float>(absPhase[j]);
   maxAbsSum_=std::max(maxAbsSum_,absSum);
  }
 }
 double maxAbsSum()const noexcept{return maxAbsSum_;}
 void reset()noexcept{history_.fill(0);absHistory_.fill(0);absHistory32_.fill(0.f);pos_=0;}
 Reading push(double x)noexcept{
  store(x);
  const auto* past=history_.data()+pos_;
  const auto* absPast=absHistory_.data()+pos_;
  const double integerPeak=std::max(absPast[0],absPast[taps/2]);
  Reading out{integerPeak,integerPeak};
  for(const auto& phase:h_){
   double value=0.,bound=0.;
   for(std::size_t j=0;j<taps;++j){
    const double contribution=phase[j]*past[j];
    value+=contribution;
    bound+=std::abs(contribution);
   }
   out.peak=std::max(out.peak,std::abs(value));
   out.bound=std::max(out.bound,bound);
  }
  return out;
 }
 double pushBound(double x)noexcept{
  store(x);
  const auto* past=absHistory_.data()+pos_;
  const auto* past32=absHistory32_.data()+pos_;
  double maxFractional=0.;
  for(const auto& phase:absH32_)maxFractional=std::max(maxFractional,static_cast<double>(absDot32(phase.data(),past32)));
  if(!std::isfinite(maxFractional)){
   // Huge finite inputs overflow FP32; use the exact FP64 path.
   maxFractional=0.;
   for(const auto& phase:absH_)maxFractional=std::max(maxFractional,absDot(phase,past));
  }
  // Round the nonnegative dot product upward enough to cover the four
  // partial sums and their final reduction in double precision.
  constexpr double roundUp=1.+32.*std::numeric_limits<float>::epsilon();
  return std::max({past[0],past[taps/2],maxFractional*roundUp});
 }
private:
 void store(double x)noexcept{
  pos_=pos_?pos_-1:taps-1;
  const double sample=std::isfinite(x)?x:0.;
  // Mirroring keeps both views contiguous when either read wraps.
  history_[pos_]=history_[pos_+taps]=sample;
  absHistory_[pos_]=absHistory_[pos_+taps]=std::abs(sample);
  absHistory32_[pos_]=absHistory32_[pos_+taps]=static_cast<float>(std::abs(sample));
 }
 static float absDot32(const float* phase,const float* past)noexcept{
#if defined(__ARM_NEON) || defined(__aarch64__)
  float32x4_t acc=vdupq_n_f32(0.f);
  for(std::size_t j=0;j<paddedTaps;j+=4)acc=vmlaq_f32(acc,vld1q_f32(phase+j),vld1q_f32(past+j));
  const float32x2_t sum2=vadd_f32(vget_low_f32(acc),vget_high_f32(acc));
  return vget_lane_f32(vpadd_f32(sum2,sum2),0);
#else
  float s0=0.f,s1=0.f,s2=0.f,s3=0.f;
  for(std::size_t j=0;j<paddedTaps;j+=4){s0+=phase[j]*past[j];s1+=phase[j+1]*past[j+1];s2+=phase[j+2]*past[j+2];s3+=phase[j+3]*past[j+3];}
  return (s0+s1)+(s2+s3);
#endif
 }
 static double absDot(const Phase& phase,const double* past)noexcept{
  double sum0=0.,sum1=0.,sum2=0.,sum3=0.;
  constexpr std::size_t grouped=taps-taps%4;
  for(std::size_t j=0;j<grouped;j+=4){
   sum0+=phase[j]*past[j];
   sum1+=phase[j+1]*past[j+1];
   sum2+=phase[j+2]*past[j+2];
   sum3+=phase[j+3]*past[j+3];
  }
  double result=(sum0+sum1)+(sum2+sum3);
  for(std::size_t j=grouped;j<taps;++j)result+=phase[j]*past[j];
  return result;
 }
};
class LookaheadLimiter {
public:
 class PreparedControls {friend class LookaheadLimiter;LimiterConfig topology_{};std::size_t latency_=0;double fs_=0,drive_=1,ceiling_=1,release_=0,link_=0;public:bool enabled()const noexcept{return topology_.enabled;}};
private:
 LimiterConfig config_;std::size_t latency_;LookaheadBuffer delayL_,delayR_;SlidingPeak peakL_,peakR_;
 TruePeakInterpolator trueL_,trueR_;
 double fs_=0,drive_=1,ceiling_=1,release_=0,link_=0,gL_=1,gR_=1;
 static bool between(double x,double lo,double hi)noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
 static std::size_t check(double fs,const LimiterConfig& c){using namespace limiter_parameters;
  if(!std::isfinite(fs)||fs<8000||fs>768000||!between(c.thresholdDb,thresholdMin,thresholdMax)||!between(c.ceilingDb,ceilingMin,ceilingMax)||!between(c.releaseMs,releaseMin,releaseMax)||!between(c.lookaheadMs,lookaheadMin,lookaheadMax)||!between(c.channelLink,linkMin,linkMax)||(c.mode!=LimiterMode::SamplePeak&&c.mode!=LimiterMode::TruePeak))throw std::invalid_argument("limiter config");
  return c.enabled?static_cast<std::size_t>(std::llround(c.lookaheadMs*.001*fs))+(c.mode==LimiterMode::TruePeak?TruePeakInterpolator::support:0):0;
 }
 static double releaseGain(double gain,double target,double a)noexcept{return target<gain?target:target+(gain-target)*a;}
public:
 static std::optional<PreparedControls> prepareControls(double fs,const LimiterConfig& c)noexcept {
  try{PreparedControls p;p.topology_=c;p.fs_=fs;p.latency_=check(fs,c);p.drive_=std::pow(10.,(c.ceilingDb-c.thresholdDb)/20);p.ceiling_=std::pow(10.,c.ceilingDb/20);p.release_=c.releaseMs==0?0:std::exp(-1000/(fs*c.releaseMs));p.link_=c.channelLink;return p;}catch(const std::invalid_argument&){return {};}
 }
 bool accepts(const PreparedControls& p)const noexcept{return p.fs_==fs_&&p.topology_.enabled==config_.enabled&&p.topology_.mode==config_.mode&&p.latency_==latency_;}
 bool applyControls(const PreparedControls& p)noexcept{if(!accepts(p))return false;drive_=p.drive_;ceiling_=p.ceiling_;release_=p.release_;link_=p.link_;return true;}
 LookaheadLimiter(double fs,LimiterConfig c):config_(c),latency_(check(fs,c)),delayL_(latency_),delayR_(latency_),peakL_(latency_+1),peakR_(latency_+1),fs_(fs){applyControls(*prepareControls(fs,c));}
 std::size_t latency()const noexcept{return latency_;}
 void reset()noexcept{delayL_.reset();delayR_.reset();peakL_.reset();peakR_.reset();trueL_.reset();trueR_.reset();gL_=gR_=1;}
 void process(double& l,double& r,double outputSampleError=0)noexcept{
  if(!config_.enabled)return;
  if(!std::isfinite(l)||!std::isfinite(r)){reset();l=r=0;return;}
  double a=l*drive_,b=r*drive_;if(!std::isfinite(a)||!std::isfinite(b)){reset();l=r=0;return;}
  const bool tp=config_.mode==LimiterMode::TruePeak;
  const double pL=peakL_.push(tp?trueL_.pushBound(a):a),pR=peakR_.push(tp?trueR_.pushBound(b):b);
  // Reserve phase-grid headroom and the filtered worst-case sample error
  // from downstream dither and float conversion.
  constexpr double phaseHeadroom=.9807852804032304; // cos(pi / (2 * phases))
  const double ceiling=tp?std::max(0.,ceiling_*phaseHeadroom-outputSampleError*trueL_.maxAbsSum()):ceiling_;
  const double tL=pL>ceiling?ceiling/pL:1,tR=pR>ceiling?ceiling/pR:1,minTarget=std::min(tL,tR);
  const double link=link_;
  gL_=releaseGain(gL_,std::min(tL,(1-link)*tL+link*minTarget),release_);
  gR_=releaseGain(gR_,std::min(tR,(1-link)*tR+link*minTarget),release_);
  l=std::clamp(delayL_.process(a)*gL_,-ceiling,ceiling);r=std::clamp(delayR_.process(b)*gR_,-ceiling,ceiling);
 }
 LimiterReading reading()const noexcept{return {20*std::log10(std::max(gL_,1e-300)),20*std::log10(std::max(gR_,1e-300))};}
};
using SamplePeakLimiter=LookaheadLimiter; // source compatibility with the earlier sample-peak API
}

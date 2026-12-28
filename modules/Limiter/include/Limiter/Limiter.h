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
struct LimiterReading {
 double leftReductionDb=0,rightReductionDb=0;
 LimiterReading deepest(const LimiterReading& o)const noexcept{return {std::min(leftReductionDb,o.leftReductionDb),std::min(rightReductionDb,o.rightReductionDb)};}
};
class SlidingPeak {
 std::size_t length_,leaves_=1,index_=0;std::vector<double> tree_;
public:
 explicit SlidingPeak(std::size_t length):length_(length){if(!length||length>65536)throw std::invalid_argument("peak window");while(leaves_<length)leaves_*=2;tree_.resize(2*leaves_);}
 void reset()noexcept{std::fill(tree_.begin(),tree_.end(),0.);index_=0;}
 double push(double x)noexcept{std::size_t i=leaves_+index_;index_=(index_+1)%length_;tree_[i]=std::abs(x);while(i>1){i/=2;tree_[i]=std::max(tree_[2*i],tree_[2*i+1]);}return tree_[1];}
};
// Windowed-sinc reconstruction at eight phases. The peak is the largest magnitude of the interpolated samples, as in
// ITU-R BS.1770 meters.
class TruePeakInterpolator {
public:
 static constexpr std::size_t taps=33, phases=8, support=taps-1;
private:
 using Phase=std::array<double,taps>;
 std::array<Phase,phases-1> h_{};
 std::array<double,2*taps> history_{};
 static constexpr std::size_t paddedTaps=36;
 std::array<std::array<float,paddedTaps>,phases-1> h32_{};
 std::array<float,2*taps+4> history32_{};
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
   for(std::size_t j=0;j<taps;++j){
    phase[j]/=sum;
    absSum+=std::abs(phase[j]);
    h32_[p-1][j]=static_cast<float>(phase[j]);
   }
   maxAbsSum_=std::max(maxAbsSum_,absSum);
  }
 }
 double maxAbsSum()const noexcept{return maxAbsSum_;}
 void reset()noexcept{history_.fill(0);history32_.fill(0.f);pos_=0;}
 // Reference in double precision.
 double push(double x)noexcept{
  store(x);
  return std::max(integerPeak(),fractionalPeak());
 }
 // The same reading in single precision for the audio callback.
 double pushFast(double x)noexcept{
  store(x);
  const auto* past=history32_.data()+pos_;
  float peak=0.f;bool finite=true;
  for(const auto& phase:h32_){const float value=std::abs(dot32(phase.data(),past));finite=finite&&std::isfinite(value);peak=std::max(peak,value);}
  // Huge finite inputs overflow FP32; use the exact FP64 path.
  return std::max(integerPeak(),finite?static_cast<double>(peak):fractionalPeak());
 }
private:
 void store(double x)noexcept{
  pos_=pos_?pos_-1:taps-1;
  const double sample=std::isfinite(x)?x:0.;
  // Mirroring keeps both views contiguous when either read wraps.
  history_[pos_]=history_[pos_+taps]=sample;
  history32_[pos_]=history32_[pos_+taps]=static_cast<float>(sample);
 }
 double integerPeak()const noexcept{return std::max(std::abs(history_[pos_]),std::abs(history_[pos_+taps/2]));}
 double fractionalPeak()const noexcept{
  double peak=0.;const auto* past=history_.data()+pos_;
  for(const auto& phase:h_){double value=0.;for(std::size_t j=0;j<taps;++j)value+=phase[j]*past[j];peak=std::max(peak,std::abs(value));}
  return peak;
 }
 static float dot32(const float* phase,const float* past)noexcept{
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
};
// Three cascaded moving averages. The kernel is nonnegative, has unity sum and spans order+1 samples, so a gain that is held for
// order+1 samples passes through exactly while every change is spread over the window. Lengths and the periodic sum reset follow
// the sources in docs/research.md.
class GainSmoother {
 struct Box {std::vector<double> ring;std::size_t pos=0;double sum=0,fresh=0;};
 std::array<Box,3> boxes_{};double scale_=1;
public:
 explicit GainSmoother(std::size_t order){
  const auto first=static_cast<std::size_t>(std::llround(.4040786*order)),second=static_cast<std::size_t>(std::llround(.3348515*order));
  const std::array<std::size_t,3> orders{first,second,order-first-second};
  for(std::size_t i=0;i<boxes_.size();++i){boxes_[i].ring.resize(orders[i]+1);scale_*=double(orders[i]+1);}
  reset();
 }
 void reset()noexcept{double level=1;for(auto& b:boxes_){std::fill(b.ring.begin(),b.ring.end(),level);level*=double(b.ring.size());b.sum=level;b.fresh=0;b.pos=0;}}
 double process(double x)noexcept{
  for(auto& b:boxes_){
   if(b.ring.size()==1)continue;
   b.sum+=x-b.ring[b.pos];b.fresh+=x;b.ring[b.pos]=x;
   // A sum built from scratch replaces the running one once per window, so rounding errors cannot accumulate.
   if(++b.pos==b.ring.size()){b.pos=0;b.sum=b.fresh;b.fresh=0;}
   x=b.sum;
  }
  return std::clamp(x/scale_,0.,1.);
 }
};
class LookaheadLimiter {
public:
 class PreparedControls {friend class LookaheadLimiter;LimiterConfig topology_{};std::size_t latency_=0;double fs_=0,drive_=1,ceiling_=1,release_=0,link_=0;public:bool enabled()const noexcept{return topology_.enabled;}};
private:
 // Linear control ramp. An edit in progress continues from its current value.
 struct Ramp {
  double value=1,target=1,step=0;std::size_t left=0;
  void set(double x,std::size_t n)noexcept{target=x;left=n;if(n)step=(x-value)/double(n);else value=x;}
  double next()noexcept{if(left){value=--left?value+step:target;}return value;}
  void finish()noexcept{value=target;left=0;}
 };
 LimiterConfig config_;std::size_t latency_;LookaheadBuffer delayL_,delayR_,delayCeiling_;SlidingPeak peakL_,peakR_;
 TruePeakInterpolator trueL_,trueR_;GainSmoother smoothL_,smoothR_;
 // drive_ maps the threshold to 1. The ceiling travels with the sample it belongs to, so an edit moves both ends together.
 Ramp drive_,ceiling_;double fs_=0,release_=0,link_=0,heldL_=1,heldR_=1,gL_=1,gR_=1,minL_=1,minR_=1;
 static bool between(double x,double lo,double hi)noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
 static std::size_t lookahead(double fs,const LimiterConfig& c)noexcept{return c.enabled?static_cast<std::size_t>(std::llround(c.lookaheadMs*.001*fs)):0;}
 // A gain step inside the interpolation filter can undo cancellation between its taps. True Peak therefore spreads every
 // attack over at least this many samples; at shorter lookaheads they come out of the filter's own delay.
 static constexpr std::size_t minimumAttack=8;
 static std::size_t attackSpan(double fs,const LimiterConfig& c)noexcept{return c.enabled&&c.mode==LimiterMode::TruePeak?std::max(lookahead(fs,c),minimumAttack):lookahead(fs,c);}
 static std::size_t check(double fs,const LimiterConfig& c){using namespace limiter_parameters;
  if(!std::isfinite(fs)||fs<8000||fs>768000||!between(c.thresholdDb,thresholdMin,thresholdMax)||!between(c.ceilingDb,ceilingMin,ceilingMax)||!between(c.releaseMs,releaseMin,releaseMax)||!between(c.lookaheadMs,lookaheadMin,lookaheadMax)||!between(c.channelLink,linkMin,linkMax)||(c.mode!=LimiterMode::SamplePeak&&c.mode!=LimiterMode::TruePeak))throw std::invalid_argument("limiter config");
  return lookahead(fs,c)+(c.enabled&&c.mode==LimiterMode::TruePeak?TruePeakInterpolator::support:0);
 }
 static double releaseGain(double gain,double target,double a)noexcept{return target<gain?target:target+(gain-target)*a;}
public:
 static std::optional<PreparedControls> prepareControls(double fs,const LimiterConfig& c)noexcept {
  try{PreparedControls p;p.topology_=c;p.fs_=fs;p.latency_=check(fs,c);p.drive_=std::pow(10.,-c.thresholdDb/20);p.ceiling_=std::pow(10.,c.ceilingDb/20);p.release_=c.releaseMs==0?0:std::exp(-1000/(fs*c.releaseMs));p.link_=c.channelLink;return p;}catch(const std::invalid_argument&){return {};}
 }
 // Delay of a limiter built from `c`, without building one; empty for a config the limiter refuses.
 static std::optional<std::size_t> latencyFor(double fs,const LimiterConfig& c)noexcept {
  try{return check(fs,c);}catch(const std::invalid_argument&){return {};}
 }
 bool accepts(const PreparedControls& p)const noexcept{return p.fs_==fs_&&p.topology_.enabled==config_.enabled&&p.topology_.mode==config_.mode&&p.latency_==latency_;}
 // Threshold and ceiling move over `ramp` samples. Release and link apply at once: they only steer the smoothed gain.
 bool applyControls(const PreparedControls& p,std::size_t ramp=0)noexcept{if(!accepts(p))return false;drive_.set(p.drive_,ramp);ceiling_.set(p.ceiling_,ramp);release_=p.release_;link_=p.link_;return true;}
 LookaheadLimiter(double fs,LimiterConfig c):config_(c),latency_(check(fs,c)),delayL_(latency_),delayR_(latency_),delayCeiling_(latency_),peakL_(latency_+1),peakR_(latency_+1),smoothL_(attackSpan(fs,c)),smoothR_(attackSpan(fs,c)),fs_(fs){applyControls(*prepareControls(fs,c));}
 std::size_t latency()const noexcept{return latency_;}
 void reset()noexcept{delayL_.reset();delayR_.reset();delayCeiling_.reset();peakL_.reset();peakR_.reset();trueL_.reset();trueR_.reset();smoothL_.reset();smoothR_.reset();drive_.finish();ceiling_.finish();heldL_=heldR_=gL_=gR_=minL_=minR_=1;}
 void process(double& l,double& r,double outputSampleError=0)noexcept{
  if(!config_.enabled)return;
  if(!std::isfinite(l)||!std::isfinite(r)){reset();l=r=0;return;}
  const double drive=drive_.next(),ceiling=ceiling_.next(),a=l*drive,b=r*drive;if(!std::isfinite(a)||!std::isfinite(b)){reset();l=r=0;return;}
  const bool tp=config_.mode==LimiterMode::TruePeak;
  const double pL=peakL_.push(tp?trueL_.pushFast(a):a),pR=peakR_.push(tp?trueR_.pushFast(b):b);
  // Reserve phase-grid headroom and the filtered worst-case sample error
  // from downstream dither and float conversion.
  constexpr double phaseHeadroom=.9807852804032304; // cos(pi / (2 * phases))
  constexpr double meterMargin=.9772372209558107;   // 0.2 dB: longer meter filters read up to 0.15 dB more near Nyquist, see docs/verification.md
  const double limit=tp?std::max(0.,phaseHeadroom*meterMargin-outputSampleError*trueL_.maxAbsSum()/ceiling):1;
  const double tL=pL>limit?limit/pL:1,tR=pR>limit?limit/pR:1,minTarget=std::min(tL,tR);
  const double link=link_;
  heldL_=releaseGain(heldL_,std::min(tL,(1-link)*tL+link*minTarget),release_);
  heldR_=releaseGain(heldR_,std::min(tR,(1-link)*tR+link*minTarget),release_);
  gL_=smoothL_.process(heldL_);gR_=smoothR_.process(heldR_);
  minL_=std::min(minL_,gL_);minR_=std::min(minR_,gR_);
  const double c=delayCeiling_.process(ceiling),bound=c*limit;
  l=std::clamp(delayL_.process(a)*gL_*c,-bound,bound);r=std::clamp(delayR_.process(b)*gR_*c,-bound,bound);
 }
 LimiterReading reading()const noexcept{return {20*std::log10(std::max(gL_,1e-300)),20*std::log10(std::max(gR_,1e-300))};}
 // The deepest reduction since the last call. Audio owner, once per callback.
 LimiterReading takeDeepest()noexcept{const LimiterReading v{20*std::log10(std::max(minL_,1e-300)),20*std::log10(std::max(minR_,1e-300))};minL_=gL_;minR_=gR_;return v;}
};
using SamplePeakLimiter=LookaheadLimiter; // source compatibility with the earlier sample-peak API
}

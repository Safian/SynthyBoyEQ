#pragma once
#include <StereoWidth/StereoWidth.h>
#include <StereoBalance/StereoBalance.h>
#include <ParameterSmoother/ParameterSmoother.h>
#include <AutoGain/ParameterContract.h>
#include <Limiter/Limiter.h>
#include <Dither/Dither.h>
#include <LookaheadBuffer/LookaheadBuffer.h>
#include <OutputProcessing/ParameterContract.h>
#include <atomic>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
namespace synthyboy::dsp {
// Monitor: the final output (after limiter, dither and bypass) is replaced on both channels by Left, Right, Mid ((L+R)/2) or Side ((L-R)/2).
enum class OutputMonitor {Off,Left,Right,Mid,Side};
struct OutputConfig {
 double inputGainDb=output_parameters::inputGainDefault,outputGainDb=output_parameters::outputGainDefault,width=width_parameters::widthDefault,balance=0;
 bool invertPolarity=false,bypass=false;
 double midGainDb=width_parameters::midGainDefault,sideGainDb=width_parameters::sideGainDefault,autoGainDb=autogain_parameters::compensationDefault;
 bool swap=false;
 OutputMonitor monitor=OutputMonitor::Off; // transient audition of one output component; not part of the serialized state
 bool delta=false; // transient Whole-EQ Delta audition (wet - dry); not part of the serialized state
};
// A limiter (or none) with its delay filled up to a fixed length, so that one with another lookahead or mode can take its place.
class LimiterStage {
 LookaheadLimiter limiter_;LookaheadBuffer padL_,padR_;bool enabled_;
 static std::size_t padding(std::size_t own,std::size_t delay){if(own>delay)throw std::invalid_argument("limiter delay");return delay-own;}
public:
 // Allocates. Without `delay` the stage has the delay of its limiter.
 LimiterStage(double fs,const LimiterConfig& c,std::optional<std::size_t> delay={}):limiter_(fs,c),padL_(padding(limiter_.latency(),delay.value_or(limiter_.latency()))),padR_(padL_.latency()),enabled_(c.enabled){}
 std::size_t latency()const noexcept{return limiter_.latency()+padL_.latency();}
 bool accepts(const LookaheadLimiter::PreparedControls& p)const noexcept{return limiter_.accepts(p);}
 bool applyControls(const LookaheadLimiter::PreparedControls& p,std::size_t ramp)noexcept{return limiter_.applyControls(p,ramp);}
 void process(double& l,double& r,double error)noexcept{if(enabled_)limiter_.process(l,r,error);l=padL_.process(l);r=padR_.process(r);}
 LimiterReading takeReading()noexcept{return enabled_?limiter_.takeDeepest():LimiterReading{};}
 void reset()noexcept{limiter_.reset();padL_.reset();padR_.reset();}
};
class OutputProcessing {
public:
 class PreparedOutput {friend class OutputProcessing;double input_=1,gain_=1,width_=100,left_=1,right_=1,wet_=1,mid_=1,side_=1,swap_=0,monWet_=0,monL_=1,monR_=0,delta_=0;};
private:
 double fs_=48000;ParameterSmoother input_,gain_,width_,left_,right_,wet_,mid_,side_,swap_,monWet_,monL_,monR_,delta_;
 LookaheadBuffer dryL_{0},dryR_{0};Dither ditherL_{1},ditherR_{2};
 // The noise of the dither pauses after 0.7 s of silence and is back with the first sample of a signal (iZotope Ozone: auto-blanking).
 // Silence is -180 dBFS, a hundredth of a 24-bit step: a filter's tail does not hold the pause up.
 static constexpr double silence=1e-9,pauseSeconds=.7;
 std::size_t quiet_=0,pause_=pauseAt(48000);
 static std::size_t pauseAt(double fs)noexcept{return static_cast<std::size_t>(fs*pauseSeconds);}
 static bool between(double x,double lo,double hi)noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
 // The limiter. Control owns the objects and audio the pointers: an exchange runs both on the same input until the new one has filled
 // its delay, then crossfades, and hands the old one back through retired_.
 std::unique_ptr<LimiterStage> owner_=std::make_unique<LimiterStage>(48000,LimiterConfig{}),pendingOwner_{};
 LimiterStage* limiter_=owner_.get();LimiterStage* next_=nullptr;
 std::size_t warm_=0,fade_=0,fadeLength_=1;bool exchanging_=false;
 std::atomic<LimiterStage*> retired_{nullptr};
 void finishExchange()noexcept{retired_.store(limiter_,std::memory_order_release);limiter_=next_;next_=nullptr;exchanging_=false;}
 void installStopped(std::unique_ptr<LimiterStage> stage)noexcept{pendingOwner_.reset();owner_=std::move(stage);limiter_=owner_.get();next_=nullptr;exchanging_=false;retired_.store(nullptr,std::memory_order_relaxed);}
public:
 OutputProcessing(){applyPrepared({},0);}
 static bool prepareOutput(const OutputConfig& x,PreparedOutput& v)noexcept{
  using namespace output_parameters;auto b=stereoBalance(x.balance);
  if(!b||!between(x.inputGainDb,inputGainMin,inputGainMax)||!between(x.outputGainDb,outputGainMin,outputGainMax)||!between(x.width,width_parameters::widthMin,width_parameters::widthMax)||!between(x.midGainDb,width_parameters::midGainMin,width_parameters::midGainMax)||!between(x.sideGainDb,width_parameters::sideGainMin,width_parameters::sideGainMax)||!between(x.autoGainDb,autogain_parameters::compensationMin,autogain_parameters::compensationMax))return false;
  auto amp=[](double db){return std::pow(10.,db/20);};PreparedOutput p;p.input_=amp(x.inputGainDb);p.gain_=amp(x.outputGainDb+x.autoGainDb)*(x.invertPolarity?-1:1);p.width_=x.width;p.left_=b->left;p.right_=b->right;p.wet_=x.bypass?0:1;p.mid_=amp(x.midGainDb);p.side_=amp(x.sideGainDb);p.swap_=x.swap?1:0;
  switch(x.monitor){case OutputMonitor::Off:break;case OutputMonitor::Left:p.monWet_=1;p.monL_=1;p.monR_=0;break;case OutputMonitor::Right:p.monWet_=1;p.monL_=0;p.monR_=1;break;case OutputMonitor::Mid:p.monWet_=1;p.monL_=.5;p.monR_=.5;break;case OutputMonitor::Side:p.monWet_=1;p.monL_=.5;p.monR_=-.5;break;default:return false;}
  p.delta_=x.delta?1.:0.;
  v=p;return true;
 }
 // All allocations and latency changes occur while stopped.
 bool prepare(double fs){if(!std::isfinite(fs)||fs<8000||fs>768000)return false;fs_=fs;quiet_=0;pause_=pauseAt(fs);installStopped(std::make_unique<LimiterStage>(fs,LimiterConfig{}));dryL_=LookaheadBuffer(0);dryR_=LookaheadBuffer(0);ditherL_.configure(0);ditherR_.configure(0);applyPrepared({},0);return true;}
 // With `delay` the limiter is padded to that many samples; refused if it needs more.
 bool configureLimiter(const LimiterConfig& c,std::optional<std::size_t> delay={}){try{auto next=std::make_unique<LimiterStage>(fs_,c,delay);LookaheadBuffer l(next->latency()),r(next->latency());installStopped(std::move(next));dryL_=std::move(l);dryR_=std::move(r);return true;}catch(const std::invalid_argument&){return false;}}
 // Control owner, while audio runs. True until audio has handed the replaced limiter back; no other one can be submitted before that.
 bool limiterBusy()noexcept{if(auto* old=retired_.exchange(nullptr,std::memory_order_acq_rel);old&&old==owner_.get())owner_=std::move(pendingOwner_);return static_cast<bool>(pendingOwner_);}
 // Control owner: allocates a limiter that takes the place of the running one without a change of the delay. Null if it is invalid, needs
 // more delay or an earlier one is still on its way. The pointer goes to exchangeLimiter on the audio owner, always.
 LimiterStage* submitLimiter(const LimiterConfig& c){if(limiterBusy())return nullptr;try{pendingOwner_=std::make_unique<LimiterStage>(fs_,c,latency());return pendingOwner_.get();}catch(const std::invalid_argument&){return nullptr;}}
 // Audio owner. The stage waits, without work, until startLimiter.
 void exchangeLimiter(LimiterStage* next,std::size_t fade)noexcept{next_=next;warm_=next->latency();fade_=fadeLength_=std::max<std::size_t>(1,fade);exchanging_=false;}
 bool limiterWaiting()const noexcept{return next_&&!exchanging_;}
 void startLimiter()noexcept{exchanging_=next_!=nullptr;}
 std::size_t exchangeSamples()const noexcept{return warm_+fade_;}
 static bool validDitherBits(int bits)noexcept{return Dither::validBits(bits);}
 bool configureDither(int bits)noexcept{return ditherL_.configure(bits)&&ditherR_.configure(bits);}
 // Control owner: the topology of the newest limiter.
 bool acceptsLimiter(const LookaheadLimiter::PreparedControls& p)const noexcept{return (pendingOwner_?pendingOwner_:owner_)->accepts(p);}
 std::optional<LookaheadLimiter::PreparedControls> prepareLimiterControls(const LimiterConfig& c)const noexcept{auto p=LookaheadLimiter::prepareControls(fs_,c);return p&&acceptsLimiter(*p)?p:std::nullopt;}
 bool applyLimiterControls(const LookaheadLimiter::PreparedControls& p,std::size_t ramp=0)noexcept{return (next_?next_:limiter_)->applyControls(p,ramp);} // audio owner
 std::size_t latency()const noexcept{return dryL_.latency();}
 LimiterReading takeLimiterReading()noexcept{return limiter_->takeReading();}
 void reset()noexcept{quiet_=0;if(next_)finishExchange();limiter_->reset();dryL_.reset();dryR_.reset();}
 void applyPrepared(const PreparedOutput& v,std::size_t n)noexcept{input_.setTarget(v.input_,n);gain_.setTarget(v.gain_,n);width_.setTarget(v.width_,n);left_.setTarget(v.left_,n);right_.setTarget(v.right_,n);wet_.setTarget(v.wet_,n);mid_.setTarget(v.mid_,n);side_.setTarget(v.side_,n);swap_.setTarget(v.swap_,n);monWet_.setTarget(v.monWet_,n);monL_.setTarget(v.monL_,n);monR_.setTarget(v.monR_,n);delta_.setTarget(v.delta_,n);}
 StereoSample input(double l,double r)noexcept{double g=input_.next();return {l*g,r*g};}
 StereoSample finish(double l,double r,double dryL,double dryR)noexcept{
  auto clean=[](double v){return std::isfinite(v)?v:0.;};
  l=clean(l);r=clean(r);dryL=clean(dryL);dryR=clean(dryR);
  const double w=width_.next(),m=mid_.next(),s=side_.next();auto stereo=stereoTransform(l,r,w,m,s);const double mixSwap=swap_.next(),g=gain_.next();
  l=clean((stereo.left+(stereo.right-stereo.left)*mixSwap)*left_.next()*g);
  r=clean((stereo.right+(stereo.left-stereo.right)*mixSwap)*right_.next()*g);
  constexpr double error=Dither::maximumSampleError()+std::numeric_limits<float>::epsilon();
  if(!exchanging_)limiter_->process(l,r,error);
  else{
   double a=l,b=r;next_->process(a,b,error);limiter_->process(l,r,error);
   if(warm_)--warm_;
   else{const double mix=fadeShape(double(fadeLength_-fade_+1)/double(fadeLength_));l+=(a-l)*mix;r+=(b-r)*mix;if(!--fade_)finishExchange();}
  }
  quiet_=std::abs(l)<silence&&std::abs(r)<silence?std::min(quiet_+1,pause_):0;
  if(ditherL_.bits()&&quiet_==pause_)l=r=0;
  else{l=ditherL_.process(l);r=ditherR_.process(r);}
  const double a=dryL_.process(dryL),b=dryR_.process(dryR),wet=wet_.next();
  StereoSample out{clean(a+(l-a)*wet),clean(b+(r-b)*wet)};
  if(wet==0)out={clean(a),clean(b)};else if(wet==1)out={clean(l),clean(r)};
  const double dm=delta_.next()*wet;
  if(dm!=0)out={clean(out.left-a*dm),clean(out.right-b*dm)};
  const double mw=monWet_.next(),ml=monL_.next(),mr=monR_.next();
  if(mw!=0){const double mono=out.left*ml+out.right*mr;out={clean(out.left+(mono-out.left)*mw),clean(out.right+(mono-out.right)*mw)};}
  return out;
 }
};
}

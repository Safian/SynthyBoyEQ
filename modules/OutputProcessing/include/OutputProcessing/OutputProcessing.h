#pragma once
#include <StereoWidth/StereoWidth.h>
#include <StereoBalance/StereoBalance.h>
#include <ParameterSmoother/ParameterSmoother.h>
#include <AutoGain/ParameterContract.h>
#include <Limiter/Limiter.h>
#include <Dither/Dither.h>
#include <LookaheadBuffer/LookaheadBuffer.h>
#include <OutputProcessing/ParameterContract.h>
#include <limits>
#include <optional>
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
};
class OutputProcessing {
public:
 class PreparedOutput {friend class OutputProcessing;double input_=1,gain_=1,width_=100,left_=1,right_=1,wet_=1,mid_=1,side_=1,swap_=0,monWet_=0,monL_=1,monR_=0;};
private:
 double fs_=48000;ParameterSmoother input_,gain_,width_,left_,right_,wet_,mid_,side_,swap_,monWet_,monL_,monR_;
 std::optional<LookaheadLimiter> limiter_;LookaheadBuffer dryL_{0},dryR_{0};Dither ditherL_{1},ditherR_{2};
 // The noise of the dither pauses after 0.7 s of silence and is back with the first sample of a signal (iZotope Ozone: auto-blanking).
 // Silence is -180 dBFS, a hundredth of a 24-bit step: a filter's tail does not hold the pause up.
 static constexpr double silence=1e-9,pauseSeconds=.7;
 std::size_t quiet_=0,pause_=pauseAt(48000);
 static std::size_t pauseAt(double fs)noexcept{return static_cast<std::size_t>(fs*pauseSeconds);}
 static bool between(double x,double lo,double hi)noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
public:
 OutputProcessing()noexcept{applyPrepared({},0);}
 static bool prepareOutput(const OutputConfig& x,PreparedOutput& v)noexcept{
  using namespace output_parameters;auto b=stereoBalance(x.balance);
  if(!b||!between(x.inputGainDb,inputGainMin,inputGainMax)||!between(x.outputGainDb,outputGainMin,outputGainMax)||!between(x.width,width_parameters::widthMin,width_parameters::widthMax)||!between(x.midGainDb,width_parameters::midGainMin,width_parameters::midGainMax)||!between(x.sideGainDb,width_parameters::sideGainMin,width_parameters::sideGainMax)||!between(x.autoGainDb,autogain_parameters::compensationMin,autogain_parameters::compensationMax))return false;
  auto amp=[](double db){return std::pow(10.,db/20);};PreparedOutput p;p.input_=amp(x.inputGainDb);p.gain_=amp(x.outputGainDb+x.autoGainDb)*(x.invertPolarity?-1:1);p.width_=x.width;p.left_=b->left;p.right_=b->right;p.wet_=x.bypass?0:1;p.mid_=amp(x.midGainDb);p.side_=amp(x.sideGainDb);p.swap_=x.swap?1:0;
  switch(x.monitor){case OutputMonitor::Off:break;case OutputMonitor::Left:p.monWet_=1;p.monL_=1;p.monR_=0;break;case OutputMonitor::Right:p.monWet_=1;p.monL_=0;p.monR_=1;break;case OutputMonitor::Mid:p.monWet_=1;p.monL_=.5;p.monR_=.5;break;case OutputMonitor::Side:p.monWet_=1;p.monL_=.5;p.monR_=-.5;break;default:return false;}
  v=p;return true;
 }
 // All allocations and latency changes occur while stopped.
 bool prepare(double fs)noexcept{if(!std::isfinite(fs)||fs<8000||fs>768000)return false;fs_=fs;quiet_=0;pause_=pauseAt(fs);limiter_.reset();dryL_=LookaheadBuffer(0);dryR_=LookaheadBuffer(0);ditherL_.configure(0);ditherR_.configure(0);applyPrepared({},0);return true;}
 bool configureLimiter(const LimiterConfig& c){try{LookaheadLimiter next(fs_,c);LookaheadBuffer l(next.latency()),r(next.latency());if(c.enabled)limiter_=std::move(next);else limiter_.reset();dryL_=std::move(l);dryR_=std::move(r);return true;}catch(const std::invalid_argument&){return false;}}
 static bool validDitherBits(int bits)noexcept{return Dither::validBits(bits);}
 bool configureDither(int bits)noexcept{return ditherL_.configure(bits)&&ditherR_.configure(bits);}
 bool acceptsLimiter(const LookaheadLimiter::PreparedControls& p)const noexcept{return limiter_?limiter_->accepts(p):!p.enabled();}
 std::optional<LookaheadLimiter::PreparedControls> prepareLimiterControls(const LimiterConfig& c)const noexcept{auto p=LookaheadLimiter::prepareControls(fs_,c);return p&&acceptsLimiter(*p)?p:std::nullopt;}
 bool applyLimiterControls(const LookaheadLimiter::PreparedControls& p,std::size_t ramp=0)noexcept{return acceptsLimiter(p)&&(!limiter_||limiter_->applyControls(p,ramp));}
 std::size_t latency()const noexcept{return dryL_.latency();}
 LimiterReading takeLimiterReading()noexcept{return limiter_?limiter_->takeDeepest():LimiterReading{};}
 void reset()noexcept{quiet_=0;if(limiter_)limiter_->reset();dryL_.reset();dryR_.reset();}
 void applyPrepared(const PreparedOutput& v,std::size_t n)noexcept{input_.setTarget(v.input_,n);gain_.setTarget(v.gain_,n);width_.setTarget(v.width_,n);left_.setTarget(v.left_,n);right_.setTarget(v.right_,n);wet_.setTarget(v.wet_,n);mid_.setTarget(v.mid_,n);side_.setTarget(v.side_,n);swap_.setTarget(v.swap_,n);monWet_.setTarget(v.monWet_,n);monL_.setTarget(v.monL_,n);monR_.setTarget(v.monR_,n);}
 StereoSample input(double l,double r)noexcept{double g=input_.next();return {l*g,r*g};}
 StereoSample finish(double l,double r,double dryL,double dryR)noexcept{
  auto clean=[](double v){return std::isfinite(v)?v:0.;};
  l=clean(l);r=clean(r);dryL=clean(dryL);dryR=clean(dryR);
  const double w=width_.next(),m=mid_.next(),s=side_.next();auto stereo=stereoTransform(l,r,w,m,s);const double mixSwap=swap_.next(),g=gain_.next();
  l=clean((stereo.left+(stereo.right-stereo.left)*mixSwap)*left_.next()*g);
  r=clean((stereo.right+(stereo.left-stereo.right)*mixSwap)*right_.next()*g);
  if(limiter_)limiter_->process(l,r,Dither::maximumSampleError()+std::numeric_limits<float>::epsilon());
  quiet_=std::abs(l)<silence&&std::abs(r)<silence?std::min(quiet_+1,pause_):0;
  if(ditherL_.bits()&&quiet_==pause_)l=r=0;
  else{l=ditherL_.process(l);r=ditherR_.process(r);}
  const double a=dryL_.process(dryL),b=dryR_.process(dryR),wet=wet_.next();
  StereoSample out{clean(a+(l-a)*wet),clean(b+(r-b)*wet)};
  if(wet==0)out={clean(a),clean(b)};else if(wet==1)out={clean(l),clean(r)};
  const double mw=monWet_.next(),ml=monL_.next(),mr=monR_.next();
  if(mw!=0){const double mono=out.left*ml+out.right*mr;out={clean(out.left+(mono-out.left)*mw),clean(out.right+(mono-out.right)*mw)};}
  return out;
 }
};
}

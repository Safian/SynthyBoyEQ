#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace synthyboy::dsp {
// Single-channel, causal interpolation -> callback -> anti-alias decimation.
class Oversampling {
 static constexpr std::size_t tapsPerPhase=32;
 static constexpr unsigned maxRatio=4;
 static constexpr std::size_t maxTaps=tapsPerPhase*maxRatio+1;
 template<std::size_t Capacity> struct History {
  std::array<float,2*Capacity+4> samples{};
  std::size_t pos=0;
  void reset()noexcept{samples.fill(0.f);pos=0;}
  void push(double value)noexcept{
   pos=pos?pos-1:Capacity-1;
   samples[pos]=samples[pos+Capacity]=static_cast<float>(value);
  }
  // Coefficients are zero-padded to a multiple of four floats.
  double filter(const float* coefficients,std::size_t count)const noexcept{
   const auto* past=samples.data()+pos;
   const auto groups=(count+3)/4*4;
#if defined(__ARM_NEON) || defined(__aarch64__)
   float32x4_t acc=vdupq_n_f32(0.f);
   for(std::size_t k=0;k<groups;k+=4)acc=vmlaq_f32(acc,vld1q_f32(coefficients+k),vld1q_f32(past+k));
   const float32x2_t sum2=vadd_f32(vget_low_f32(acc),vget_high_f32(acc));
   return vget_lane_f32(vpadd_f32(sum2,sum2),0);
#else
   float a=0.f,b=0.f,c=0.f,d=0.f;
   for(std::size_t k=0;k<groups;k+=4){a+=coefficients[k]*past[k];b+=coefficients[k+1]*past[k+1];c+=coefficients[k+2]*past[k+2];d+=coefficients[k+3]*past[k+3];}
   return (a+b)+(c+d);
#endif
  }
 };
 unsigned ratio_=1;
 std::size_t n_=1;
 std::array<float,(maxTaps+3)/4*4> h_{};
 std::array<std::array<float,(tapsPerPhase+1+3)/4*4>,maxRatio> interpolation_{};
 History<tapsPerPhase+1> lowRate_;
 History<maxTaps> highRate_;
public:
 explicit Oversampling(unsigned ratio=1){if(!configure(ratio))throw std::invalid_argument("oversampling ratio");}
 bool configure(unsigned ratio)noexcept{
  if(ratio!=1&&ratio!=2&&ratio!=4)return false;
  ratio_=ratio;
  n_=tapsPerPhase*ratio+1;
  h_.fill(0.f);for(auto& phase:interpolation_)phase.fill(0.f);
  std::array<double,maxTaps> design{};
  const double pi=3.14159265358979323846,fc=.45/ratio;
  const auto mid=static_cast<int>(n_/2);
  double sum=0;
  for(std::size_t k=0;k<n_;++k){
   const int t=static_cast<int>(k)-mid;
   const double angle=2*pi*k/(n_-1);
   const double window=.42-.5*std::cos(angle)+.08*std::cos(2*angle);
   design[k]=window*(t?std::sin(2*pi*fc*t)/(pi*t):2*fc);
   sum+=design[k];
  }
  for(std::size_t k=0;k<n_;++k){
   h_[k]=static_cast<float>(design[k]/sum);
   interpolation_[k%ratio][k/ratio]=h_[k];
  }
  reset();
  return true;
 }
 unsigned ratio()const noexcept{return ratio_;}
 std::size_t latency()const noexcept{return ratio_==1?0:(n_-1)/ratio_;}
 void reset()noexcept{lowRate_.reset();highRate_.reset();}
 // Callback must be bounded and noexcept; called ratio() times per input sample.
 template<class F> double process(double x,F&& f)noexcept{
  if(!std::isfinite(x))x=0;
  if(ratio_==1){const double y=f(x);return std::isfinite(y)?y:0;}
  const double scaled=x*ratio_;
  lowRate_.push(std::isfinite(scaled)?scaled:0);
  double retained=0;
  for(unsigned phase=0;phase<ratio_;++phase){
   // Phase p only sees nonzero input at h[p], h[p+ratio], and so on.
   const double u=lowRate_.filter(interpolation_[phase].data(),tapsPerPhase+(phase==0));
   const double v=f(std::isfinite(u)?u:0);
   highRate_.push(std::isfinite(v)?v:0);
   // All high-rate values enter history. The caller only observes phase zero.
   if(phase==0)retained=highRate_.filter(h_.data(),n_);
  }
  return std::isfinite(retained)?retained:0;
 }
};
}

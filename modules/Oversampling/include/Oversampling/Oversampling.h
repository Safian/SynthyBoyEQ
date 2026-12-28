#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace synthyboy::dsp {
// Single-channel, causal interpolation -> callback -> anti-alias decimation. One halfband stage per octave.
class Oversampling {
 template<std::size_t Capacity> struct History {
  std::array<float,2*Capacity> samples{};
  std::size_t pos=0;
  void reset()noexcept{samples.fill(0.f);pos=0;}
  void push(double value)noexcept{
   pos=pos?pos-1:Capacity-1;
   samples[pos]=samples[pos+Capacity]=static_cast<float>(value);
  }
  double at(std::size_t age)const noexcept{return samples[pos+age];}
  // Capacity is a multiple of four floats.
  double filter(const std::array<float,Capacity>& coefficients)const noexcept{
   const auto* past=samples.data()+pos;
#if defined(__ARM_NEON) || defined(__aarch64__)
   float32x4_t acc=vdupq_n_f32(0.f);
   for(std::size_t k=0;k<Capacity;k+=4)acc=vmlaq_f32(acc,vld1q_f32(coefficients.data()+k),vld1q_f32(past+k));
   const float32x2_t sum2=vadd_f32(vget_low_f32(acc),vget_high_f32(acc));
   return vget_lane_f32(vpadd_f32(sum2,sum2),0);
#else
   float a=0.f,b=0.f,c=0.f,d=0.f;
   for(std::size_t k=0;k<Capacity;k+=4){a+=coefficients[k]*past[k];b+=coefficients[k+1]*past[k+1];c+=coefficients[k+2]*past[k+2];d+=coefficients[k+3]*past[k+3];}
   return (a+b)+(c+d);
#endif
  }
 };
 // Halfband low-pass of 2*Side-1 taps, Kaiser window. Apart from the centre tap of one half, every second tap is zero: Side taps remain.
 template<std::size_t Side> struct Stage {
  static_assert(Side%4==0);
  static constexpr std::size_t centre=Side-1; // group delay in high-rate samples, odd
  std::array<float,Side> interpolation{},decimation{};
  History<Side> input,even;
  History<Side/2> odd;
  explicit Stage(double beta)noexcept{
   constexpr double pi=3.14159265358979323846;
   const auto bessel=[](double x){double sum=1,term=1;for(int k=1;k<40;++k){term*=(x*.5/k)*(x*.5/k);sum+=term;}return sum;};
   std::array<double,Side> h{};double sum=0;
   for(std::size_t i=0;i<Side;++i){
    const double t=2.*double(i)-double(centre),r=t/double(centre);
    h[i]=std::sin(.5*pi*t)/(pi*t)*bessel(beta*std::sqrt(std::max(0.,1-r*r)))/bessel(beta);sum+=h[i];
   }
   // Both phases carry half of the unity DC gain.
   for(std::size_t i=0;i<Side;++i){decimation[i]=static_cast<float>(h[i]*.5/sum);interpolation[i]=static_cast<float>(h[i]/sum);}
  }
  void reset()noexcept{input.reset();even.reset();odd.reset();}
  std::array<double,2> up(double x)noexcept{input.push(x);return {input.filter(interpolation),input.at(centre/2)};}
  // The odd sample of a pair follows the even one, so it only meets the centre tap of later outputs.
  double down(double first,double second)noexcept{
   even.push(first);
   const double y=even.filter(decimation)+.5*odd.at(centre/2);
   odd.push(second);return y;
  }
 };
 // 48 taps per half pass 20 kHz at 44.1 kHz and stop its image. The second octave has a wide transition band and needs far less.
 using Outer=Stage<48>;
 using Inner=Stage<12>;
 static double finite(double x)noexcept{return std::isfinite(x)?x:0;}
 unsigned ratio_=1;
 Outer outer_{6.76};
 Inner inner_{8.5};
 double aligned_=0; // one doubled-rate sample, so that the inner delay is a whole number of input samples
public:
 // Passband edge as a fraction of the input rate.
 static constexpr double passband=20000./44100.;
 explicit Oversampling(unsigned ratio=1){if(!configure(ratio))throw std::invalid_argument("oversampling ratio");}
 bool configure(unsigned ratio)noexcept{
  if(ratio!=1&&ratio!=2&&ratio!=4)return false;
  ratio_=ratio;reset();return true;
 }
 unsigned ratio()const noexcept{return ratio_;}
 std::size_t latency()const noexcept{return ratio_==1?0:Outer::centre+(ratio_==4?(Inner::centre+1)/2:0);}
 void reset()noexcept{outer_.reset();inner_.reset();aligned_=0;}
 // Callback must be bounded and noexcept; called ratio() times per input sample.
 template<class F> double process(double x,F&& f)noexcept{
  x=finite(x);
  if(ratio_==1)return finite(f(x));
  const auto shaped=[&](double u)noexcept{return finite(f(finite(u)));};
  auto pair=outer_.up(x);
  if(ratio_==2){const double first=shaped(pair[0]),second=shaped(pair[1]);return finite(outer_.down(first,second));}
  for(auto& sample:pair){
   const auto inner=inner_.up(sample);
   const double first=shaped(inner[0]),second=shaped(inner[1]);
   sample=std::exchange(aligned_,inner_.down(first,second));
  }
  return finite(outer_.down(pair[0],pair[1]));
 }
};
}

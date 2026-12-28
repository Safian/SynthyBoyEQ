#pragma once
#include <Biquad/Biquad.h>
#include <algorithm>
#include <array>
#include <cstddef>
// Second-order sections that follow the magnitude of an analog prototype up to Nyquist. The poles come from the analog
// impulse response, the numerator is solved from the wanted magnitude (M. Vicanek, Matched Second Order Digital Filters,
// 2016). Everything is written in p = sin^2(w/2), where the squared magnitude of 1+c1/z+c2/z^2 is a quadratic.
// The forms below avoid the cancellation of the published ones at low frequencies. Control thread only.
namespace synthyboy::dsp::matched {
struct Quadratic {double c0=0,c1=0,c2=0;
 double at(double p) const noexcept {return c0+p*(c1+p*c2);}
 double slopeAt(double p) const noexcept {return c1+2*p*c2;}
};
inline double position(double fs,double f) noexcept {const double s=std::sin(pi*f/fs);return s*s;}
struct Poles {double a1=0,a2=0;Quadratic square{};};
// Poles of s^2+2*damping*s+1 at the frequency w, in radians per sample.
inline Poles impulseInvariant(double w,double damping) noexcept {
 const double x=damping*w,r=std::exp(-x),root=w*std::sqrt(std::abs(1-damping*damping));
 const bool real=damping>1;
 const double half=real?std::sinh(root/2):std::sin(root/2),h=real?-half*half:half*half,s=std::sinh(x/2)*std::sinh(x/2);
 // h stands for sin^2 of half the pole angle and is negative for two real poles.
 const double dc=4*r*(s+h);
 return {-2*r*(1-2*h),r*r,{dc*dc,32*r*r*(s-std::cosh(x)*h),16*r*r}};
}
// Minimum-phase 1/z polynomial with the given squared magnitude. Empty when the quadratic touches zero inside the band.
inline std::optional<std::array<double,3>> factor(const Quadratic& q) noexcept {
 const double end=q.at(1);
 if(!(q.c0>=0)||!(end>=0))return {};
 const double s0=std::sqrt(q.c0),s1=std::sqrt(end),inner=2*q.c0+q.c1+2*s0*s1;
 // Rounding alone may push a double zero (high pass) below 0.
 if(!(inner>=-1e-9*(s0+s1)*(s0+s1)))return {};
 const double w=(s0+s1)/2,n0=(w+std::sqrt(std::max(0.,inner))/2)/2;
 if(!(n0>0)||!std::isfinite(n0))return {};
 return std::array<double,3>{n0,(s0-s1)/2,q.c2/(16*n0)};
}
inline std::optional<BiquadCoefficients> section(const Quadratic& numerator,const Poles& poles) noexcept {
 const auto n=factor(numerator);if(!n)return {};
 return normalize((*n)[0],(*n)[1],(*n)[2],1,poles.a1,poles.a2);
}
// 0 dB: the zeros lie on the poles. An edit through 0 dB then glides within one structure.
inline BiquadCoefficients flat(const Poles& p) noexcept {return {1,p.a1,p.a2,p.a1,p.a2};}
// Swaps poles and zeros, so both sections in series are flat. Empty when a zero is not inside the unit circle.
inline std::optional<BiquadCoefficients> inverse(const BiquadCoefficients& c) noexcept {return normalize(1,c.a1,c.a2,c.b0,c.b1,c.b2);}
// Quadratic with a fixed value at 0 Hz and the smallest relative error found at the given points: least squares, weighted
// towards the largest error from pass to pass. No iteration on poles, so the result moves continuously with the target.
template<std::size_t N> Quadratic fit(double dc,const std::array<double,N>& p,const std::array<double,N>& target) noexcept {
 std::array<double,N> weight{},error{};weight.fill(1);
 Quadratic q{dc,0,0};
 for(int pass=0;pass<8;++pass){
  double aa=0,ab=0,bb=0,ay=0,by=0,cc=0,cy=0;
  for(std::size_t i=0;i<N;++i){
   const double a=p[i]/target[i],b=p[i]*a,y=1-dc/target[i],w=weight[i]*weight[i];
   aa+=w*a*a;ab+=w*a*b;bb+=w*b*b;ay+=w*a*y;by+=w*b*y;
   const double c=b-a,z=y+dc*a;cc+=w*c*c;cy+=w*c*z; // the same with the value at Nyquist held at 0
  }
  const double det=aa*bb-ab*ab;
  q.c1=(ay*bb-by*ab)/det;q.c2=(by*aa-ay*ab)/det;
  if(!(q.at(1)>=0)){q.c2=cy/cc;q.c1=-dc-q.c2;}
  double worst=0,top=0;
  for(std::size_t i=0;i<N;++i){error[i]=std::abs(q.at(p[i])/target[i]-1);worst=std::max(worst,error[i]);}
  if(!(worst>1e-12))break;
  for(std::size_t i=0;i<N;++i){weight[i]*=std::sqrt(error[i]/worst+1e-3);top=std::max(top,weight[i]);}
  for(std::size_t i=0;i<N;++i)weight[i]/=top;
 }
 return q;
}
// Frequencies for a fit: even on a log axis up to 20 kHz at 44.1 kHz, denser around the given resonances. The number of
// points is constant, so a small move of a control never makes the design jump.
inline constexpr std::size_t fitSpread=24,fitNear=7;
template<std::size_t R> std::array<double,fitSpread+fitNear*R> fitPoints(double fs,double from,const std::array<double,R>& resonances,double q) noexcept {
 std::array<double,fitSpread+fitNear*R> out{};std::size_t count=0;const double top=fs*(20000./44100.);
 // A broad curve is most accurate in the audio range with no point above it. A sharp one needs the points above, or its zeros
 // can leave the unit circle. The limit moves over from Q 1.5 to Q 3.
 const double limit=top+(.499*fs-top)*std::clamp((q-1.5)/1.5,0.,1.);
 for(std::size_t i=0;i<fitSpread;++i)out[count++]=from*std::pow(top/from,double(i)/double(fitSpread-1));
 for(double f:resonances)for(double offset:{0.,.25,-.25,.5,-.5,1.,-1.})out[count++]=std::clamp(f*(1+offset/q),from,limit);
 return out;
}
}

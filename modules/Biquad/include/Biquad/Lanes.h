#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif
namespace synthyboy::dsp {
// The largest magnitude of some doubles, as the upper half of its bits without the sign, exponent on top. It finds values that are
// not finite or too small to matter without the arithmetic unit, which a comparison of doubles would stall.
class Magnitude {
 std::uint32_t rest_=0;
#if defined(__ARM_NEON)
 uint32x4_t most_=vdupq_n_u32(0);
#endif
public:
 static constexpr std::uint32_t notFinite=0x7ff00000u,negligible=0x01a56e1fu;   // infinity and 1e-300
 Magnitude& add(const double* x,std::size_t n) noexcept {
#if defined(__ARM_NEON)
  for(;n>=4;n-=4,x+=4)most_=vmaxq_u32(most_,vbicq_u32(vreinterpretq_u32_f32(vld2q_f32(reinterpret_cast<const float*>(x)).val[1]),vdupq_n_u32(0x80000000u)));
#endif
  for(;n;--n,++x){std::uint64_t bits;std::memcpy(&bits,x,8);rest_=std::max(rest_,std::uint32_t(bits>>32)&0x7fffffffu);}
  return *this;
 }
 // Four results at once: every one by itself would wait for the vector unit.
 static std::array<std::uint32_t,4> of(const Magnitude& a,const Magnitude& b,const Magnitude& c,const Magnitude& d) noexcept {
  std::array<std::uint32_t,4> top{};
#if defined(__ARM_NEON)
  const auto pair=[](const Magnitude& x,const Magnitude& y){return vpmax_u32(vpmax_u32(vget_low_u32(x.most_),vget_high_u32(x.most_)),vpmax_u32(vget_low_u32(y.most_),vget_high_u32(y.most_)));};
  vst1q_u32(top.data(),vcombine_u32(pair(a,b),pair(c,d)));
#endif
  return {std::max(top[0],a.rest_),std::max(top[1],b.rest_),std::max(top[2],c.rest_),std::max(top[3],d.rest_)};
 }
 bool finite() const noexcept {return of(*this,{},{},{})[0]<notFinite;}
};
// One or two double-precision channels for the filter kernels, which are written once for both. Two channels are one NEON
// register on ARM64 and two interleaved scalars elsewhere: ARMv7 NEON has no double precision.
struct Mono {
 double a;
 static Mono load(const double* x,const double*) noexcept {return {*x};}
 static Mono of(double x,double) noexcept {return {x};}
 void store(double* x,double*) const noexcept {*x=a;}
 friend Mono operator+(Mono x,Mono y) noexcept {return {x.a+y.a};}
 friend Mono operator-(Mono x,Mono y) noexcept {return {x.a-y.a};}
 friend Mono operator*(Mono x,Mono y) noexcept {return {x.a*y.a};}
 // x+y*z and x-y*z
 static Mono add(Mono x,Mono y,Mono z) noexcept {return {x.a+y.a*z.a};}
 static Mono sub(Mono x,Mono y,Mono z) noexcept {return {x.a-y.a*z.a};}
};
#if defined(__aarch64__)
struct Pair {
 float64x2_t v;
 static Pair load(const double* x,const double* y) noexcept {return {vld1q_lane_f64(y,vld1q_dup_f64(x),1)};}
 static Pair of(double x,double y) noexcept {return {float64x2_t{x,y}};}
 void store(double* x,double* y) const noexcept {vst1q_lane_f64(x,v,0);vst1q_lane_f64(y,v,1);}
 friend Pair operator+(Pair x,Pair y) noexcept {return {vaddq_f64(x.v,y.v)};}
 friend Pair operator-(Pair x,Pair y) noexcept {return {vsubq_f64(x.v,y.v)};}
 friend Pair operator*(Pair x,Pair y) noexcept {return {vmulq_f64(x.v,y.v)};}
 static Pair add(Pair x,Pair y,Pair z) noexcept {return {vfmaq_f64(x.v,y.v,z.v)};}
 static Pair sub(Pair x,Pair y,Pair z) noexcept {return {vfmsq_f64(x.v,y.v,z.v)};}
};
#else
struct Pair {
 double a,b;
 static Pair load(const double* x,const double* y) noexcept {return {*x,*y};}
 static Pair of(double x,double y) noexcept {return {x,y};}
 void store(double* x,double* y) const noexcept {*x=a;*y=b;}
 friend Pair operator+(Pair x,Pair y) noexcept {return {x.a+y.a,x.b+y.b};}
 friend Pair operator-(Pair x,Pair y) noexcept {return {x.a-y.a,x.b-y.b};}
 friend Pair operator*(Pair x,Pair y) noexcept {return {x.a*y.a,x.b*y.b};}
 static Pair add(Pair x,Pair y,Pair z) noexcept {return {x.a+y.a*z.a,x.b+y.b*z.b};}
 static Pair sub(Pair x,Pair y,Pair z) noexcept {return {x.a-y.a*z.a,x.b-y.b*z.b};}
};
#endif
}

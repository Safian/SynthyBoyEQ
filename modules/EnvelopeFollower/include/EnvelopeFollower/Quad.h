#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif
namespace synthyboy::dsp {
// Four single-precision lanes without branches: a comparison selects, so a noisy level costs the same as a steady one.
struct Quad {
#if defined(__ARM_NEON)
 float32x4_t v;
 static Quad of(float x) noexcept {return {vdupq_n_f32(x)};}
 static Quad load(const float* x) noexcept {return {vld1q_f32(x)};}
 void store(float* x) const noexcept {vst1q_f32(x,v);}
 friend Quad operator+(Quad a,Quad b) noexcept {return {vaddq_f32(a.v,b.v)};}
 friend Quad operator-(Quad a,Quad b) noexcept {return {vsubq_f32(a.v,b.v)};}
 friend Quad operator*(Quad a,Quad b) noexcept {return {vmulq_f32(a.v,b.v)};}
 static Quad min(Quad a,Quad b) noexcept {return {vminq_f32(a.v,b.v)};}
 static Quad max(Quad a,Quad b) noexcept {return {vmaxq_f32(a.v,b.v)};}
 // a+b*c
 static Quad add(Quad a,Quad b,Quad c) noexcept {return {vmlaq_f32(a.v,b.v,c.v)};}
 // a>b ? x : y, for a and b that are not both negative: then the bits compare like the numbers,
 // and NaN is over all of them. GCC takes a comparison of singles apart into four scalar ones on ARMv7.
 static Quad above(Quad a,Quad b,Quad x,Quad y) noexcept {return {vbslq_f32(vcgtq_s32(vreinterpretq_s32_f32(a.v),vreinterpretq_s32_f32(b.v)),x.v,y.v)};}
 // Four samples of four signals, stored sample by sample.
 static void interleave(float* to,Quad a,Quad b,Quad c,Quad d) noexcept {vst4q_f32(to,(float32x4x4_t{{a.v,b.v,c.v,d.v}}));}
#else
 float v[4];
 template<class F> static Quad each(F&& f) noexcept {return {{f(0),f(1),f(2),f(3)}};}
 static Quad of(float x) noexcept {return {{x,x,x,x}};}
 static Quad load(const float* x) noexcept {return {{x[0],x[1],x[2],x[3]}};}
 void store(float* x) const noexcept {std::copy_n(v,4,x);}
 friend Quad operator+(Quad a,Quad b) noexcept {return each([&](int i){return a.v[i]+b.v[i];});}
 friend Quad operator-(Quad a,Quad b) noexcept {return each([&](int i){return a.v[i]-b.v[i];});}
 friend Quad operator*(Quad a,Quad b) noexcept {return each([&](int i){return a.v[i]*b.v[i];});}
 static Quad min(Quad a,Quad b) noexcept {return each([&](int i){return std::min(a.v[i],b.v[i]);});}
 static Quad max(Quad a,Quad b) noexcept {return each([&](int i){return std::max(a.v[i],b.v[i]);});}
 static Quad add(Quad a,Quad b,Quad c) noexcept {return a+b*c;}
 static Quad above(Quad a,Quad b,Quad x,Quad y) noexcept {return each([&](int i){return a.v[i]<=b.v[i]?y.v[i]:x.v[i];});}
 static void interleave(float* to,Quad a,Quad b,Quad c,Quad d) noexcept {for(int i=0;i<4;++i){to[4*i]=a.v[i];to[4*i+1]=b.v[i];to[4*i+2]=c.v[i];to[4*i+3]=d.v[i];}}
#endif
 // Of values that are not negative.
 static Quad root(Quad a) noexcept {
#if defined(__aarch64__)
  return {vsqrtq_f32(a.v)};
#elif defined(__ARM_NEON)
  // Reciprocal root with two Newton steps (ARM ARM, VRSQRTE and VRSQRTS); 0 stays 0.
  const auto x=vmaxq_f32(a.v,vdupq_n_f32(1e-36f));auto e=vrsqrteq_f32(x);
  e=vmulq_f32(e,vrsqrtsq_f32(vmulq_f32(x,e),e));e=vmulq_f32(e,vrsqrtsq_f32(vmulq_f32(x,e),e));
  return above(a,of(1e-36f),{vmulq_f32(x,e)},of(0));
#else
  return each([&](int i){return std::sqrt(a.v[i]);});
#endif
 }
 // The binary exponent of a positive normal value, and the value without it, between sqrt(1/2) and sqrt(2).
 static void split(Quad a,Quad& exponent,Quad& mantissa) noexcept {
#if defined(__ARM_NEON)
  const auto bits=vreinterpretq_s32_f32(a.v),power=vshrq_n_s32(vsubq_s32(bits,vdupq_n_s32(0x3f3504f3)),23);
  exponent={vcvtq_f32_s32(power)};mantissa={vreinterpretq_f32_s32(vsubq_s32(bits,vshlq_n_s32(power,23)))};
#else
  for(int i=0;i<4;++i){
   std::int32_t bits;std::memcpy(&bits,&a.v[i],4);const std::int32_t apart=bits-0x3f3504f3,power=(apart-((apart%8388608+8388608)%8388608))/8388608;
   exponent.v[i]=float(power);bits-=power*8388608;std::memcpy(&mantissa.v[i],&bits,4);
  }
#endif
 }
};
// Eight lanes in two registers: the second one uses the time the first one waits for its results.
struct Twin {
 Quad a,b;
 static Twin of(float x) noexcept {const Quad q=Quad::of(x);return {q,q};}
 friend Twin operator+(Twin x,Twin y) noexcept {return {x.a+y.a,x.b+y.b};}
 friend Twin operator-(Twin x,Twin y) noexcept {return {x.a-y.a,x.b-y.b};}
 friend Twin operator*(Twin x,Twin y) noexcept {return {x.a*y.a,x.b*y.b};}
 static Twin min(Twin x,Twin y) noexcept {return {Quad::min(x.a,y.a),Quad::min(x.b,y.b)};}
 static Twin max(Twin x,Twin y) noexcept {return {Quad::max(x.a,y.a),Quad::max(x.b,y.b)};}
 static Twin add(Twin x,Twin y,Twin z) noexcept {return {Quad::add(x.a,y.a,z.a),Quad::add(x.b,y.b,z.b)};}
 static void split(Twin x,Twin& exponent,Twin& mantissa) noexcept {Quad::split(x.a,exponent.a,mantissa.a);Quad::split(x.b,exponent.b,mantissa.b);}
};
// offset+scale*ln(a) for positive normal values, in a Quad or Twin: the exponent, and a polynomial for the mantissa fitted at Chebyshev
// points, within 4e-8.
template<class Q> Q scaledLog(Q a,float scale,float offset) noexcept {
 Q m,e;Q::split(a,e,m);
 // Pairs side by side (Estrin) instead of one long chain.
 const auto of=[](float x){return Q::of(x);};
 const Q x=m-of(1),x2=x*x,x4=x2*x2;
 const Q low=Q::add(Q::add(of(2.861100627e-08f),of(.9999998572f),x),Q::add(of(-.5000094529f),of(.3333570974f),x),x2);
 const Q high=Q::add(Q::add(Q::add(of(-.2495212849f),of(.1988280259f),x),Q::add(of(-.1740591183f),of(.1636587996f),x),x2),of(-.09842353539f),x4);
 return Q::add(Q::add(of(offset),Q::add(low,high,x4),of(scale)),e,of(scale*.6931471806f));
}
}

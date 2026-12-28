#pragma once
#include <cmath>
#include <complex>
#include <optional>
namespace synthyboy::dsp {
inline constexpr double pi=3.1415926535897932384626433832795;
struct BiquadCoefficients {
 double b0=1,b1=0,b2=0,a1=0,a2=0;
 bool valid() const noexcept {
  return std::isfinite(b0)&&std::isfinite(b1)&&std::isfinite(b2)&&std::isfinite(a1)&&std::isfinite(a2)&&std::abs(a2)<1 && 1+a1+a2>0 && 1-a1+a2>0;
 }
 // z1 = exp(-j w). A caller with many filters computes it once for each point.
 std::complex<double> response(std::complex<double> z1) const noexcept {
  const double c1=z1.real(),s1=z1.imag(),c2=c1*c1-s1*s1,s2=2*c1*s1;
  const double nr=b0+b1*c1+b2*c2,ni=b1*s1+b2*s2,dr=1+a1*c1+a2*c2,di=a1*s1+a2*s2,scale=1/(dr*dr+di*di);
  return {(nr*dr+ni*di)*scale,(ni*dr-nr*di)*scale};
 }
 std::complex<double> response(double radians) const noexcept {return response(std::polar(1.0,-radians));}
};
// Linear blend for a glide. Two stable sets give a stable one, because the stability triangle of (a1,a2) is convex.
inline BiquadCoefficients blend(const BiquadCoefficients& a,const BiquadCoefficients& b,double mix) noexcept {
 return {a.b0+(b.b0-a.b0)*mix,a.b1+(b.b1-a.b1)*mix,a.b2+(b.b2-a.b2)*mix,a.a1+(b.a1-a.a1)*mix,a.a2+(b.a2-a.a2)*mix};
}
inline std::optional<BiquadCoefficients> normalize(double b0,double b1,double b2,double a0,double a1,double a2) noexcept {
 if(!std::isfinite(a0)||a0==0) return {};
 BiquadCoefficients c{b0/a0,b1/a0,b2/a0,a1/a0,a2/a0}; return c.valid()?std::optional<BiquadCoefficients>{c}:std::nullopt;
}
inline bool validFrequency(double fs,double f) noexcept {return std::isfinite(fs)&&std::isfinite(f)&&fs>0&&f>0&&f<fs*0.5;}
// A stored frequency as a filter at this rate can have it.
inline double usableFrequency(double fs,double f) noexcept {const double top=fs*.49;return f>top?top:f;}
// Shared RBJ frequency/Q preparation; each filter owns its numerator.
struct BiquadQTerms {double cosine,alpha;};
inline std::optional<BiquadQTerms> prepareBiquadQ(double fs,double f,double q) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0)return {};
 const double w=2*pi*f/fs;
 return BiquadQTerms{std::cos(w),std::sin(w)/(2*q)};
}
// The history of a direct-form section is scaled by its own poles, so it only fits a filter of nearly the same frequency.
// Up to a third of an octave a kept history overshoots no more than a fresh filter; from half an octave it does (measured).
inline bool sharesHistory(double fromHz,double toHz) noexcept {
 constexpr double third=1.2599210498948732;
 return fromHz>0&&toHz>0&&toHz<=fromHz*third&&fromHz<=toHz*third;
}
class Biquad {
 BiquadCoefficients c_{}; double s1_=0,s2_=0;
public:
 bool configure(BiquadCoefficients c) noexcept {if(!c.valid())return false;c_=c;reset();return true;}
 void reset() noexcept {s1_=s2_=0;}
 // Audio owner, while streaming: the next coefficients act on the running state. The caller passes valid sets only;
 // every linear blend of two valid sets is valid, because the stability triangle of (a1,a2) is convex.
 void glide(const BiquadCoefficients& c) noexcept {c_=c;}
 void adoptState(const Biquad& from) noexcept {s1_=from.s1_;s2_=from.s2_;}
 // One comparison each for the two rare cases: on an ARM32 core a comparison waits for the arithmetic before it.
 double process(double x) noexcept {
  const double y=c_.b0*x+s1_, n1=c_.b1*x-c_.a1*y+s2_, n2=c_.b2*x-c_.a2*y, size=std::abs(n1)+std::abs(n2);
  if(!std::isfinite(size+std::abs(y))){reset();return 0;}   // a non-finite input ends up in one of the three
  if(size<1e-300)s1_=s2_=0;else{s1_=n1;s2_=n2;}
  return y;
 }
};
}

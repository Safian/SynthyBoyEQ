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
 std::complex<double> response(double radians) const noexcept {
  auto z=std::polar(1.0,-radians); return (b0+b1*z+b2*z*z)/(1.0+a1*z+a2*z*z);
 }
};
inline std::optional<BiquadCoefficients> normalize(double b0,double b1,double b2,double a0,double a1,double a2) noexcept {
 if(!std::isfinite(a0)||a0==0) return {};
 BiquadCoefficients c{b0/a0,b1/a0,b2/a0,a1/a0,a2/a0}; return c.valid()?std::optional<BiquadCoefficients>{c}:std::nullopt;
}
inline bool validFrequency(double fs,double f) noexcept {return std::isfinite(fs)&&std::isfinite(f)&&fs>0&&f>0&&f<fs*0.5;}
// Shared RBJ frequency/Q preparation; each filter owns its numerator.
struct BiquadQTerms {double cosine,alpha;};
inline std::optional<BiquadQTerms> prepareBiquadQ(double fs,double f,double q) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(q)||q<=0)return {};
 const double w=2*pi*f/fs;
 return BiquadQTerms{std::cos(w),std::sin(w)/(2*q)};
}
class Biquad {
 BiquadCoefficients c_{}; double s1_=0,s2_=0;
public:
 bool configure(BiquadCoefficients c) noexcept {if(!c.valid())return false;c_=c;reset();return true;}
 void reset() noexcept {s1_=s2_=0;}
 double process(double x) noexcept {
  if(!std::isfinite(x)){reset();return 0;}
  double y=c_.b0*x+s1_, n1=c_.b1*x-c_.a1*y+s2_, n2=c_.b2*x-c_.a2*y;
  if(!std::isfinite(y)||!std::isfinite(n1)||!std::isfinite(n2)){reset();return 0;}
  s1_=std::abs(n1)<1e-300?0:n1; s2_=std::abs(n2)<1e-300?0:n2; return y;
 }
};
}

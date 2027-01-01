#pragma once
#include <Biquad/Biquad.h>
#include <array>
// Trapezoidal state variable filter (A. Simper, SvfLinearTrapOptimised2, Cytomic 2013). Any stable biquad has exactly one
// such form: the numerator n0 s^2+n1 s+n2 over s^2+k s+1, s being the analog frequency over the corner.
namespace synthyboy::dsp {
struct StateVariableForm {
 double g=1,k=1,n0=1,n1=1,n2=1;
 static StateVariableForm from(const BiquadCoefficients& c) noexcept {
  const double low=1-c.a1+c.a2,high=1+c.a1+c.a2,g=std::sqrt(high/low);
  return {g,2*(1-c.a2)/std::sqrt(high*low),(c.b0-c.b1+c.b2)/low,2*(c.b0-c.b2)/(g*low),(c.b0+c.b1+c.b2)/high};
 }
};
// The two integrator states of the state variable form.
using IntegratorState=std::array<double,2>;
// The integrator states and the states of a transposed direct form II section with the same coefficients, exchanged so that the
// output goes on as it was: both give the same next two outputs for silence.
class StateExchange {
 double c0_,c1_,d0_,d1_,a1_;
public:
 explicit StateExchange(const BiquadCoefficients& c) noexcept {
  const auto f=StateVariableForm::from(c);
  const double a1=1/(1+f.g*(f.g+f.k)),a2=f.g*a1,a3=f.g*a2,m1=f.n1-f.n0*f.k,m2=f.n2-f.n0;
  c0_=m1*a1+m2*a2;c1_=m2*(1-a3)-m1*a2;
  d0_=c0_*(2*a1-1)+c1_*2*a2;d1_=c1_*(1-2*a3)-c0_*2*a2;a1_=c.a1;
 }
 IntegratorState toDirect(const IntegratorState& z) const noexcept {const double y=c0_*z[0]+c1_*z[1];return {y,d0_*z[0]+d1_*z[1]+a1_*y};}
 // A section whose numerator cancels its poles does not show its states; they then start at 0.
 IntegratorState toIntegrators(const IntegratorState& s) const noexcept {
  const double det=c0_*d1_-c1_*d0_,size=std::abs(c0_*d1_)+std::abs(c1_*d0_),y1=s[1]-a1_*s[0];
  if(!(std::abs(det)>1e-12*size)||!(size>1e-24))return {};
  return {(s[0]*d1_-c1_*y1)/det,(c0_*y1-d0_*s[0])/det};
 }
};
}

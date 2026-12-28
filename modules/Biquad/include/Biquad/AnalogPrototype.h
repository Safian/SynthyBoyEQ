#pragma once
#include <cmath>
// Squared magnitudes of the analog prototypes at the frequency ratio r=f/f0. Gains are in dB.
namespace synthyboy::dsp::analog {
inline double bell(double r,double q,double gain) noexcept {const double a=std::pow(10.,gain/40),d=(1-r*r)*(1-r*r),b=r*r/(q*q);return (d+b*a*a)/(d+b/(a*a));}
inline double highShelf(double r,double q,double gain) noexcept {
 const double a=std::pow(10.,gain/40),b=a*r*r/(q*q),n=1-a*r*r,d=a-r*r;return a*a*(n*n+b)/(d*d+b);}
inline double lowShelf(double r,double q,double gain) noexcept {return std::pow(10.,gain/10)*highShelf(r,q,-gain);}
inline double notch(double r,double q) noexcept {const double d=(1-r*r)*(1-r*r);return d/(d+r*r/(q*q));}
inline double bandPass(double r,double q) noexcept {const double d=(1-r*r)*(1-r*r),b=r*r/(q*q);return b/(d+b);}
}

#pragma once
#include <Biquad/Biquad.h>
#include <LowCutFilter/LowCutFilter.h>
#include <HighCutFilter/HighCutFilter.h>
#include <FractionalSlope/ParameterContract.h>
#include <array>
#include <cstddef>
#include <algorithm>
namespace synthyboy::dsp {
inline constexpr std::size_t cutMaxSections=(cut_parameters::maxSlope/cut_parameters::step+1)/2;
inline constexpr std::size_t powerLawPairs=4,powerLawSections=powerLawPairs+1; // eight first-order factors paired into SOS, and one correction
inline constexpr double butterworthQ=.70710678118654752440;
// Coefficients in processing order, zero sections means identity.
template<std::size_t Max> struct SectionDesign {
 std::array<BiquadCoefficients,Max> coefficients{};std::size_t count=0;
 std::complex<double> response(double radians) const noexcept {std::complex<double> h=1;for(std::size_t i=0;i<count;++i)h*=coefficients[i].response(radians);return h;}
};
enum class CutDirection {HighPass,LowPass};
inline bool validContinuousSlope(double slope) noexcept {return std::isfinite(slope)&&slope>=cut_parameters::minSlope&&slope<=cut_parameters::maxSlope;}
inline bool discreteSlope(double slope) noexcept {return validContinuousSlope(slope)&&std::fmod(slope,cut_parameters::step)==0.;}
// Analog magnitude of a cut of any order, for the phase modes and the graph. The order is slope/6, so an integer order is
// the Butterworth response. Q acts on the sharpest section only and Q 0.707 leaves the response alone; between 6 and
// 12 dB/oct its effect fades out, because one pole has no resonance. No causal fractional IIR or exact brickwall is claimed.
inline std::optional<double> cutMagnitudeTarget(double fs,double fc,double frequency,double slope,CutDirection direction,bool brickwall=false,double q=butterworthQ) noexcept {
 if(!validFrequency(fs,fc)||!std::isfinite(frequency)||frequency<0||frequency>fs*.5||(!brickwall&&!validContinuousSlope(slope))||(direction!=CutDirection::HighPass&&direction!=CutDirection::LowPass)||!std::isfinite(q)||q<=0)return {};
 const bool low=direction==CutDirection::LowPass;
 if(brickwall){if(frequency==fc)return .5;return (frequency<fc)==low?1.:0.;}
 if(frequency==0)return low?1.:0.;
 const double order=slope/cut_parameters::step,octave=std::log(frequency/fc),x=2*order*(low?octave:-octave);
 // Stable softplus avoids overflow and loss at deep stopband.
 const double softplus=std::max(0.,x)+std::log1p(std::exp(-std::abs(x)));
 double gain=std::exp(-.5*softplus);
 if(q!=butterworthQ&&order>1){
  const double sharpest=1/(2*std::sin(pi/(2*order))),d=2*std::sinh(octave),plain=1/(sharpest*sharpest),k=butterworthQ/q;
  gain*=std::pow((d*d+plain)/(d*d+plain*k*k),.5*std::min(1.,order-1));
 }
 return gain;
}
// Butterworth cascade of matched sections, -3.0103 dB at the requested corner. Q acts on the sharpest section only, so
// Q 0.707 is the plain Butterworth cut and the level at the corner moves by q/0.707. One pole (6 dB/oct) ignores it.
// A nominal 6 dB/oct/order is a UI convention; analog asymptote is 20*log10(2) dB/order/oct.
inline std::optional<SectionDesign<cutMaxSections>> butterworthCut(double fs,double f,unsigned slope,CutDirection direction,double resonance=butterworthQ) noexcept {
 if(!validFrequency(fs,f)||!std::isfinite(resonance)||resonance<=0||slope<cut_parameters::minSlope||slope>cut_parameters::maxSlope||slope%cut_parameters::step||
    (direction!=CutDirection::HighPass&&direction!=CutDirection::LowPass))return {};
 SectionDesign<cutMaxSections> result;const unsigned order=slope/cut_parameters::step;
 if(order%2){auto c=direction==CutDirection::LowPass?firstOrderHighCut(fs,f):firstOrderLowCut(fs,f);if(!c)return {};result.coefficients[result.count++]=*c;}
 // Low-Q sections first, high-Q sections last to reduce internal gain peaks.
 for(unsigned k=order/2;k>0;--k){const double q=(k==1?resonance/butterworthQ:1.)/(2*std::sin((2*k-1)*pi/(2*order)));auto c=direction==CutDirection::LowPass?highCut(fs,f,q):lowCut(fs,f,q);if(!c)return {};result.coefficients[result.count++]=*c;}
 return result;
}
// Power law |H|=(f/pivot)^exponent over the audio range: alternating real poles and zeros, even on a log axis from low to
// high, as matched-z factors. Their common error towards Nyquist is smooth, so one fitted section removes it. A negative
// exponent is the inverse of the positive one. The pivot is 0 dB within the accuracy of the fit. This is a fractional power building block, not a fractional cut filter.
inline std::optional<SectionDesign<powerLawSections>> powerLaw(double fs,double low,double high,double pivot,double exponent) noexcept {
 if(!validFrequency(fs,low)||!std::isfinite(high)||!validFrequency(fs,pivot)||!(low<high)||!std::isfinite(exponent)||std::abs(exponent)>1)return {};
 SectionDesign<powerLawSections> result;if(exponent==0)return result;
 constexpr std::size_t N=powerLawPairs*2,points=32;
 const double e=std::abs(exponent),logRatio=std::log(high/low);
 std::array<double,N> zero{},pole{};
 for(std::size_t i=0;i<N;++i){const double mid=(static_cast<double>(i)+.5)/N;
  zero[i]=std::exp(-2*pi*low/fs*std::exp(logRatio*(mid-e/(2*N))));pole[i]=std::exp(-2*pi*low/fs*std::exp(logRatio*(mid+e/(2*N))));}
 for(std::size_t i=0;i<powerLawPairs;++i)
  result.coefficients[i]={1,-zero[2*i]-zero[2*i+1],zero[2*i]*zero[2*i+1],-pole[2*i]-pole[2*i+1],pole[2*i]*pole[2*i+1]};
 result.count=powerLawPairs;
 const double from=20,to=fs*(20000./44100.);
 std::array<double,points> p{},target{};
 for(std::size_t i=0;i<points;++i){const double f=from*std::pow(to/from,double(i)/double(points-1));
  p[i]=matched::position(fs,f);target[i]=std::pow(f/pivot,2*e)/std::norm(result.response(2*pi*f/fs));}
 const auto n=matched::factor(matched::fit(target[0],p,target));if(!n)return {};
 result.coefficients[result.count++]={(*n)[0],(*n)[1],(*n)[2],0,0};
 for(std::size_t i=0;i<result.count;++i){auto& c=result.coefficients[i];
  if(exponent<0){const auto swapped=matched::inverse(c);if(!swapped)return {};c=*swapped;}
  if(!c.valid())return {};}
 return result;
}
}

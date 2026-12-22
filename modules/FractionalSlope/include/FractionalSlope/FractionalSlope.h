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
inline constexpr std::size_t powerLawPairs=4; // eight first-order factors paired into SOS
// Coefficients in processing order, zero sections means identity.
template<std::size_t Max> struct SectionDesign {
 std::array<BiquadCoefficients,Max> coefficients{};std::size_t count=0;
 std::complex<double> response(double radians) const noexcept {std::complex<double> h=1;for(std::size_t i=0;i<count;++i)h*=coefficients[i].response(radians);return h;}
};
enum class CutDirection {HighPass,LowPass};
inline bool validContinuousSlope(double slope) noexcept {return std::isfinite(slope)&&slope>=cut_parameters::minSlope&&slope<=cut_parameters::maxSlope;}
inline bool discreteSlope(double slope) noexcept {return validContinuousSlope(slope)&&std::fmod(slope,cut_parameters::step)==0.;}
// Magnitude target only. No causal fractional IIR or exact brickwall is claimed.
inline std::optional<double> cutMagnitudeTarget(double fs,double fc,double frequency,double slope,CutDirection direction,bool brickwall=false) noexcept {
 if(!validFrequency(fs,fc)||!std::isfinite(frequency)||frequency<0||frequency>fs*.5||(!brickwall&&!validContinuousSlope(slope))||(direction!=CutDirection::HighPass&&direction!=CutDirection::LowPass))return {};
 const bool low=direction==CutDirection::LowPass;
 if(brickwall){if(frequency==fc)return .5;return (frequency<fc)==low?1.:0.;}
 if(frequency==0)return low?1.:0.;
 if(frequency==fs*.5)return low?0.:1.;
 const double warped=std::tan(pi*(frequency/fs)),corner=std::tan(pi*(fc/fs));
 if(!(corner>0)||!std::isfinite(corner)||warped<0||std::isnan(warped))return {};
 if(warped==0)return low?1.:0.;
 if(std::isinf(warped))return low?0.:1.;
 const double x=2*(slope/cut_parameters::step)*(low?1.:-1.)*(std::log(warped)-std::log(corner));
 // Stable softplus avoids overflow and loss at deep stopband.
 const double softplus=std::max(0.,x)+std::log1p(std::exp(-std::abs(x)));
 return std::exp(-.5*softplus);
}
// Exact digital bilinear-transform Butterworth, -3.0103 dB at the requested corner.
// A nominal 6 dB/oct/order is a UI convention; analog asymptote is 20*log10(2) dB/order/oct.
inline std::optional<SectionDesign<cutMaxSections>> butterworthCut(double fs,double f,unsigned slope,CutDirection direction) noexcept {
 if(!validFrequency(fs,f)||slope<cut_parameters::minSlope||slope>cut_parameters::maxSlope||slope%cut_parameters::step||
    (direction!=CutDirection::HighPass&&direction!=CutDirection::LowPass))return {};
 SectionDesign<cutMaxSections> result;const unsigned order=slope/cut_parameters::step;
 if(order%2){auto c=direction==CutDirection::LowPass?firstOrderHighCut(fs,f):firstOrderLowCut(fs,f);if(!c)return {};result.coefficients[result.count++]=*c;}
 // Low-Q sections first, high-Q sections last to reduce internal gain peaks.
 for(unsigned k=order/2;k>0;--k){const double q=1/(2*std::sin((2*k-1)*pi/(2*order)));auto c=direction==CutDirection::LowPass?highCut(fs,f,q):lowCut(fs,f,q);if(!c)return {};result.coefficients[result.count++]=*c;}
 return result;
}
// Finite-band Oustaloup-style power-law approximation in the bilinear prewarped domain.
// Normalize at pivot; this is a fractional power building block, not a fractional cut filter.
inline std::optional<SectionDesign<powerLawPairs>> powerLaw(double fs,double low,double high,double pivot,double exponent) noexcept {
 if(!validFrequency(fs,low)||!validFrequency(fs,high)||!validFrequency(fs,pivot)||!(low<high)||pivot<low||pivot>high||!std::isfinite(exponent)||std::abs(exponent)>1)return {};
 SectionDesign<powerLawPairs> result;if(exponent==0)return result;
 constexpr std::size_t N=powerLawPairs*2;
 const double lo=std::tan(pi*low/fs),hi=std::tan(pi*high/fs),logRatio=std::log(hi/lo);
 std::array<BiquadCoefficients,N> one{};
 for(std::size_t i=0;i<N;++i){const double mid=(static_cast<double>(i)+.5)/N;
  const double z=lo*std::exp(logRatio*(mid-exponent/(2*N))),p=lo*std::exp(logRatio*(mid+exponent/(2*N)));
  auto c=normalize(1+z,z-1,0,1+p,p-1,0);if(!c)return {};one[i]=*c;}
 result.count=powerLawPairs;
 for(std::size_t i=0;i<powerLawPairs;++i){const auto& a=one[2*i];const auto& b=one[2*i+1];
  BiquadCoefficients c{a.b0*b.b0,a.b0*b.b1+a.b1*b.b0,a.b1*b.b1,a.a1+b.a1,a.a1*b.a1};if(!c.valid())return {};result.coefficients[i]=c;}
 const double mag=std::abs(result.response(2*pi*pivot/fs));if(!std::isfinite(mag)||mag<=0)return {};
 const double g=std::pow(mag,-1./powerLawPairs);for(std::size_t i=0;i<result.count;++i){auto& c=result.coefficients[i];c.b0*=g;c.b1*=g;c.b2*=g;if(!c.valid())return {};}
 return result;
}
}

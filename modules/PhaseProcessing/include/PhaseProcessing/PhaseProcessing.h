#pragma once
#include <PhaseProcessing/Convolution.h>
#include <PhaseProcessing/SplitTransform.h>
#include <memory>
#include <vector>
#include <complex>
#include <cmath>
#include <algorithm>
#include <utility>
namespace synthyboy::dsp {
namespace phase_detail {
// A full bank of 30 dB boosts (1e36) must stay designable; the limit keeps the coefficients of the float32 convolver finite.
inline constexpr double maxMagnitude=1e37;
inline bool validGrid(std::size_t bins,std::size_t taps)noexcept{
 if(bins<3||bins>32769||taps<1||taps>firMaxTaps)return false;
 const auto n=(bins-1)*2;return !(n&(n-1))&&taps<n;
}
inline bool validMagnitude(const std::vector<double>& magnitude,std::size_t taps)noexcept{
 if(!validGrid(magnitude.size(),taps))return false;
 for(double a:magnitude)if(!std::isfinite(a)||a<0||a>maxMagnitude)return false;
 return true;
}
}
// Window design of a FIR from a one-sided spectrum on a uniform grid from DC to Nyquist: the inverse transform, delayed by
// `delay` samples, under a Hann window that rises to 1 at the delay and falls to the last tap. `zeroPhase` takes both sides
// of the centre from the causal half, so the result is exactly symmetric. Empty when the request is invalid. `spectrum(k)` is the
// complex value of bin k.
template<class Spectrum> std::vector<float> windowedImpulse(Spectrum spectrum,std::size_t bins,std::size_t taps,std::size_t delay,bool zeroPhase=false){
 if(!phase_detail::validGrid(bins,taps)||delay>=taps)return {};
 for(std::size_t k=0;k<bins;++k){const std::complex<double> a=spectrum(k);if(!std::isfinite(a.real())||!std::isfinite(a.imag())||std::abs(a)>phase_detail::maxMagnitude*1.001)return {};}
 // Only the samples under the window; with `zeroPhase` one side of the centre.
 const std::size_t after=taps-delay,first=zeroPhase?0:delay,count=zeroPhase?std::max(after,delay+1):taps;
 std::vector<double> response(count);
 SplitTransform((bins-1)*2,count).inverse(spectrum,-std::ptrdiff_t(first),count,response.data());
 const double pi=3.14159265358979323846;
 std::vector<float> next(taps);
 for(std::size_t i=0;i<taps;++i){
  const bool before=i<delay;
  const std::size_t distance=before?delay-i:i-delay;
  const double window=.5+.5*std::cos(pi*double(distance)/double(before?delay+1:taps-delay));
  next[i]=static_cast<float>(response[before&&!zeroPhase?first-distance:first+distance]*window);
 }
 return next;
}
inline std::vector<float> windowedImpulse(const std::vector<std::complex<double>>& spectrum,std::size_t taps,std::size_t delay,bool zeroPhase=false){
 return windowedImpulse([&](std::size_t k){return spectrum[k];},spectrum.size(),taps,delay,zeroPhase);
}
// Odd linear-phase FIR designed from a sampled, nonnegative magnitude target, from a signed zero-phase amplitude (the cross
// paths of a stereo matrix can be negative), or centred from a complex spectrum, which then need not be symmetric.
// One channel. Configuration allocates and requires the filter to be stopped.
class LinearPhaseFIR {
 std::shared_ptr<const FIRKernel> kernel_;
 PartitionedConvolver convolver_;
 bool replace(std::vector<float> h){
  auto kernel=std::make_shared<FIRKernel>();
  if(!kernel->replace(std::move(h))||!convolver_.prepare(kernel->coefficients().size(),1))return false;
  kernel_=std::move(kernel);
  return convolver_.set({FIRBasis::LeftRight,{kernel_.get()}});
 }
public:
 LinearPhaseFIR(){replace({1.f});}
 bool configure(const std::vector<double>& magnitude,std::size_t taps){
  return phase_detail::validMagnitude(magnitude,taps)&&configureAmplitude(magnitude,taps);
 }
 bool configureAmplitude(const std::vector<double>& amplitude,std::size_t taps){
  if(!(taps&1))return false;
  return replace(windowedImpulse({amplitude.begin(),amplitude.end()},taps,taps/2,true));
 }
 // The owner of an unsymmetric result still reports the taps/2 samples of delay.
 bool configureSpectrum(const std::vector<std::complex<double>>& spectrum,std::size_t taps){
  if(!(taps&1))return false;
  return replace(windowedImpulse(spectrum,taps,taps/2));
 }
 std::size_t latency()const noexcept{return coefficients().size()/2;}
 const std::vector<float>& coefficients()const noexcept{return kernel_->coefficients();}
 void reset()noexcept{convolver_.reset();}
 double process(double x)noexcept{double unused=0;convolver_.process(x,unused);return x;}
};
}

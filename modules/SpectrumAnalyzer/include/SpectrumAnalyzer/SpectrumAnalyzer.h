#pragma once
#include <FFT/FFT.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <optional>
#include <cstdint>
namespace synthyboy::dsp {
inline constexpr double spectrumPi=3.1415926535897932384626433832795;
inline double amplitudeToDb(double a) noexcept {return 20*std::log10(std::max(a,1e-15));}
inline double powerToDb(double p) noexcept {return 10*std::log10(std::max(p,1e-30));}
enum class WindowFunction {Rectangular,Hann,Hamming,Blackman};
class SpectrumAnalyzer {
 FFT fft_;std::vector<double> window_;std::vector<std::complex<double>> buffer_;double sum_=0,sumSquares_=0;bool valid_=false;
public:
 explicit SpectrumAnalyzer(std::size_t n,WindowFunction window=WindowFunction::Hann):fft_(n),window_(n),buffer_(n){
  for(std::size_t i=0;i<n;++i){const double a=2*spectrumPi*i/n;double w=1;
   switch(window){case WindowFunction::Rectangular:break;case WindowFunction::Hann:w=.5-.5*std::cos(a);break;case WindowFunction::Hamming:w=.54-.46*std::cos(a);break;case WindowFunction::Blackman:w=.42-.5*std::cos(a)+.08*std::cos(2*a);break;default:throw std::invalid_argument("window");}
   window_[i]=w;sum_+=w;sumSquares_+=w*w;
  }
  if(!(sum_>0)||!(sumSquares_>0))throw std::invalid_argument("window normalization");
 }
 std::size_t size()const noexcept{return buffer_.size();}
 std::size_t bins()const noexcept{return size()/2+1;}
 // One-sided mean-square energy, not coherent amplitude. Nyquist and DC have no factor of 2.
 double powerScale(std::size_t k) const noexcept {return k<bins()?((k==0||k==size()/2)?1.:2.)/(size()*sumSquares_):0.;}
 const std::complex<double>* complexBins() const noexcept {return valid_?buffer_.data():nullptr;}
 bool analyzeFrame(const float* input,std::size_t n,double* amplitude,double* power,std::size_t count) noexcept {
  valid_=false;if(!input||n!=size()||count<bins())return false;
  for(std::size_t i=0;i<n;++i){if(!std::isfinite(input[i]))return false;buffer_[i]=input[i]*window_[i];}
  if(!fft_.transform(buffer_.data(),n))return false;
  for(std::size_t i=0;i<bins();++i){if(amplitude)amplitude[i]=std::abs(buffer_[i])*((i==0||i==n/2)?1.:2.)/sum_;if(power)power[i]=std::norm(buffer_[i])*powerScale(i);}
  valid_=true;return true;
 }
 bool analyze(const float* input,std::size_t n,double* magnitude,std::size_t count) noexcept {return magnitude&&analyzeFrame(input,n,magnitude,nullptr,count);}
};
// Same-grid overlap heuristic, not a psychoacoustic masking model. Caller owns buffers.
inline bool spectrumCollision(const double* first,const double* second,std::size_t bins,double floorDb,double maxDifferenceDb,std::uint8_t* flags) noexcept {
 if(!first||!second||!flags||bins<2||!std::isfinite(floorDb)||!std::isfinite(maxDifferenceDb)||maxDifferenceDb<0)return false;
 for(std::size_t k=0;k<bins;++k)if(!std::isfinite(first[k])||!std::isfinite(second[k])||first[k]<0||second[k]<0)return false;
 for(std::size_t k=0;k<bins;++k){const auto a=amplitudeToDb(first[k]),b=amplitudeToDb(second[k]);flags[k]=static_cast<std::uint8_t>(k!=0&&first[k]>0&&second[k]>0&&a>=floorDb&&b>=floorDb&&std::abs(a-b)<=maxDifferenceDb);}
 return true;
}
struct SpectrumPeak {double frequencyHz,amplitudeDb;std::size_t bin;};
// Analysis-worker-owned display data; not a second FFT and not a GPU renderer.
class SpectrumDisplayState {
 std::vector<double> smoothPower_,peakDb_;bool first_=true,frozen_=false,hold_=false;
public:
 explicit SpectrumDisplayState(std::size_t bins):smoothPower_(bins),peakDb_(bins,-300){if(bins<2||bins>32769)throw std::invalid_argument("spectrum bins");}
 void freeze(bool x) noexcept {frozen_=x;}
 void peakHold(bool x) noexcept {hold_=x;if(!x)clearHold();}
 void clearHold() noexcept {std::fill(peakDb_.begin(),peakDb_.end(),-300.);}
 void reset() noexcept {std::fill(smoothPower_.begin(),smoothPower_.end(),0.);clearHold();first_=true;}
 bool update(const double* amplitude,std::size_t count,double elapsedMs,double smoothingMs) noexcept {
  if(!amplitude||count!=smoothPower_.size()||!std::isfinite(elapsedMs)||elapsedMs<0||!std::isfinite(smoothingMs)||smoothingMs<0)return false;
  for(std::size_t i=0;i<count;++i)if(!std::isfinite(amplitude[i])||amplitude[i]<0||amplitude[i]>1e150)return false;
  if(frozen_)return true;
  double alpha=(first_||smoothingMs==0)?0:std::exp(-elapsedMs/smoothingMs);
  for(std::size_t i=0;i<count;++i){double p=amplitude[i]*amplitude[i];smoothPower_[i]=alpha*smoothPower_[i]+(1-alpha)*p;if(hold_)peakDb_[i]=std::max(peakDb_[i],amplitudeToDb(amplitude[i]));}first_=false;return true;
 }
 bool copyDb(double* out,std::size_t count,double fs,double tiltDbPerOct=0,bool held=false) const noexcept {
  if(!out||count<smoothPower_.size()||!std::isfinite(fs)||fs<=0||!std::isfinite(tiltDbPerOct))return false;
  const double df=fs/(2*(smoothPower_.size()-1));
  for(std::size_t i=0;i<smoothPower_.size();++i){const double db=held&&hold_?peakDb_[i]:powerToDb(smoothPower_[i]);out[i]=db+tiltDbPerOct*std::log2(std::max(df*i,df)/1000.);}
  return true;
 }
 // Nearest local maximum on the log-frequency axis; parabola in log amplitude refines bin position.
 std::optional<SpectrumPeak> findPeakNear(double targetHz,double fs,double maxOctaves,double minimumDb=-100) const noexcept {
  if(first_||!std::isfinite(targetHz)||targetHz<=0||!std::isfinite(fs)||fs<=0||!std::isfinite(maxOctaves)||maxOctaves<0||!std::isfinite(minimumDb))return {};
  const double df=fs/(2*(smoothPower_.size()-1));std::optional<SpectrumPeak> result;double nearest=maxOctaves;
  for(std::size_t i=1;i+1<smoothPower_.size();++i){const double a=powerToDb(smoothPower_[i-1]),b=powerToDb(smoothPower_[i]),c=powerToDb(smoothPower_[i+1]);if(!(b>=a&&b>c&&b>=minimumDb))continue;
   const double denominator=a-2*b+c;const double delta=denominator<0?std::clamp(.5*(a-c)/denominator,-.5,.5):0;
   const double f=(i+delta)*df,d=std::abs(std::log2(f/targetHz));if(d<=nearest){nearest=d;result=SpectrumPeak{f,b-.25*(a-c)*delta,i};}
  }return result;
 }
};
// Windowed stream on analysis worker, not audio callback. Gaps discard incomplete windows.
class SpectrumStream {
 SpectrumAnalyzer analyzer_;std::vector<float> ring_,frame_;std::vector<double> amplitudes_,powers_;
 std::size_t hop_,write_=0,filled_=0,sinceFrame_=0;std::uint64_t expected_=0;bool started_=false;
public:
 SpectrumStream(std::size_t n,std::size_t hop,WindowFunction w=WindowFunction::Hann):analyzer_(n,w),ring_(n),frame_(n),amplitudes_(analyzer_.bins()),powers_(analyzer_.bins()),hop_(hop){if(!hop||hop>n)throw std::invalid_argument("hop");}
 void reset() noexcept {write_=filled_=sinceFrame_=0;started_=false;}
 // Callback receives exclusive end sample index, coherent amplitudes, mean-square powers, bins.
 // Callback must not retain pointers beyond its invocation. A gap (including overflow) restarts filling.
 template<class Callback> bool push(const float* samples,std::size_t count,std::uint64_t firstSample,Callback&& onFrame){
  if((count&&!samples)||count>UINT64_MAX-firstSample)return false;
  if(!count)return true;
  if(!started_||firstSample!=expected_){reset();started_=true;}
  for(std::size_t i=0;i<count;++i){if(!std::isfinite(samples[i])){reset();return false;}ring_[write_]=samples[i];write_=(write_+1)%ring_.size();
   bool emit=false;if(filled_<ring_.size()){++filled_;emit=filled_==ring_.size();}else emit=++sinceFrame_>=hop_;
   if(emit){sinceFrame_=0;for(std::size_t j=0;j<ring_.size();++j)frame_[j]=ring_[(write_+j)%ring_.size()];
    if(!analyzer_.analyzeFrame(frame_.data(),frame_.size(),amplitudes_.data(),powers_.data(),amplitudes_.size())){reset();return false;}
    onFrame(firstSample+i+1,amplitudes_.data(),powers_.data(),amplitudes_.size());}
  }expected_=firstSample+count;return true;
 }
};
}

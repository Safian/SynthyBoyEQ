#pragma once
#include <FFT/FFT.h>
#include <array>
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
 // Factor from |bin| to the peak amplitude of a sine on that bin.
 double amplitudeScale(std::size_t k) const noexcept {return k<bins()?((k==0||k==size()/2)?1.:2.)/sum_:0.;}
 // dB from the power of one bin to the peak level of a sine on it: 3.01 dB for RMS to peak plus the noise bandwidth of the window.
 double sineOffsetDb() const noexcept {return powerToDb(2.*size()*sumSquares_/(sum_*sum_));}
 // Two real channels in one complex transform: x = left + i right. The spectra separate by their conjugate symmetry.
 bool analyzePair(const float* left,const float* right,std::size_t n,std::complex<double>* outLeft,std::complex<double>* outRight,std::size_t count) noexcept {
  valid_=false;if(!left||!right||!outLeft||!outRight||n!=size()||count<bins())return false;
  for(std::size_t i=0;i<n;++i){if(!std::isfinite(left[i])||!std::isfinite(right[i]))return false;buffer_[i]={left[i]*window_[i],right[i]*window_[i]};}
  if(!fft_.transform(buffer_.data(),n))return false;
  for(std::size_t k=0;k<bins();++k){
   const auto a=buffer_[k],b=buffer_[k?n-k:0];
   outLeft[k]={.5*(a.real()+b.real()),.5*(a.imag()-b.imag())};
   outRight[k]={.5*(a.imag()+b.imag()),.5*(b.real()-a.real())};
  }
  return true;
 }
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
// With two channels each is smoothed on its own and every bin shows the louder one, so that a signal in one channel keeps its level.
class SpectrumDisplayState {
 std::array<std::vector<double>,2> channelPower_;std::vector<double> peakDb_,octaves_;unsigned channels_;bool first_=true,frozen_=false,hold_=false;
 std::size_t bins()const noexcept{return peakDb_.size();}
 template<class PowerAt> bool smooth(std::size_t count,double elapsedMs,double smoothingMs,PowerAt powerAt) noexcept {
  if(count!=bins()||!std::isfinite(elapsedMs)||elapsedMs<0||!std::isfinite(smoothingMs)||smoothingMs<0)return false;
  for(unsigned c=0;c<channels_;++c)for(std::size_t i=0;i<count;++i){const double p=powerAt(c,i);if(!std::isfinite(p)||p<0||p>1e300)return false;}
  if(frozen_)return true;
  const double alpha=(first_||smoothingMs==0)?0:std::exp(-elapsedMs/smoothingMs);
  for(unsigned c=0;c<channels_;++c){auto& power=channelPower_[c];for(std::size_t i=0;i<count;++i){const double p=powerAt(c,i);power[i]=alpha*power[i]+(1-alpha)*p;if(hold_)peakDb_[i]=std::max(peakDb_[i],powerToDb(p));}}
  first_=false;return true;
 }
public:
 explicit SpectrumDisplayState(std::size_t bins,unsigned channels=1):peakDb_(bins,-300),channels_(channels){if(bins<2||bins>32769||channels<1||channels>2)throw std::invalid_argument("spectrum bins");for(unsigned c=0;c<channels;++c)channelPower_[c].resize(bins);octaves_.resize(bins);for(std::size_t i=1;i<bins;++i)octaves_[i]=std::log2(double(i));}
 // Smoothed squared amplitude of the louder channel.
 double power(std::size_t i)const noexcept{return channels_==1?channelPower_[0][i]:std::max(channelPower_[0][i],channelPower_[1][i]);}
 void freeze(bool x) noexcept {frozen_=x;}
 void peakHold(bool x) noexcept {hold_=x;if(!x)clearHold();}
 void clearHold() noexcept {std::fill(peakDb_.begin(),peakDb_.end(),-300.);}
 void reset() noexcept {for(auto& power:channelPower_)std::fill(power.begin(),power.end(),0.);clearHold();first_=true;}
 bool update(const double* amplitude,std::size_t count,double elapsedMs,double smoothingMs) noexcept {
  if(!amplitude||channels_!=1)return false;
  return smooth(count,elapsedMs,smoothingMs,[&](unsigned,std::size_t i){return amplitude[i]<0?-1.:amplitude[i]*amplitude[i];});
 }
 // Two channels, as squared amplitudes.
 bool updatePair(const double* left,const double* right,std::size_t count,double elapsedMs,double smoothingMs) noexcept {
  if(!left||!right||channels_!=2)return false;
  return smooth(count,elapsedMs,smoothingMs,[&](unsigned c,std::size_t i){return c?right[i]:left[i];});
 }
 bool copyDb(double* out,std::size_t count,double fs,double tiltDbPerOct=0,bool held=false) const noexcept {
  if(!out||count<bins()||!std::isfinite(fs)||fs<=0||!std::isfinite(tiltDbPerOct))return false;
  const double first=std::log2(fs/(2*(bins()-1))/1000.);   // the lowest bin above DC; DC takes its tilt
  for(std::size_t i=0;i<bins();++i){const double db=held&&hold_?peakDb_[i]:powerToDb(power(i));out[i]=db+tiltDbPerOct*(first+octaves_[i]);}
  return true;
 }
 // Nearest peak that stands out on the log-frequency axis: ripples of a noise floor or on the flank of a peak do not count. A peak
 // stands out by its prominence, the height over the higher of the two valleys that part it from anything higher; it counts from
 // half the largest prominence within reach. A parabola in log amplitude refines the bin position.
 std::optional<SpectrumPeak> findPeakNear(double targetHz,double fs,double maxOctaves,double minimumDb=-100) const noexcept {
  if(first_||!std::isfinite(targetHz)||targetHz<=0||!std::isfinite(fs)||fs<=0||!std::isfinite(maxOctaves)||maxOctaves<0||!std::isfinite(minimumDb))return {};
  const double df=fs/(2*(bins()-1)),floor=std::pow(10.,minimumDb/10);
  const auto prominence=[&](std::size_t i){
   const double top=power(i);double left=top,right=top;
   for(std::size_t k=i;k-->0&&power(k)<=top;)left=std::min(left,power(k));
   for(std::size_t k=i+1;k<bins()&&power(k)<=top;++k)right=std::min(right,power(k));
   return powerToDb(top)-powerToDb(std::max({left,right,floor}));
  };
  const auto eachPeak=[&](auto&& visit){
   for(std::size_t i=1;i+1<bins();++i){
    if(!(power(i)>=power(i-1)&&power(i)>power(i+1)&&power(i)>=floor))continue;
    const double a=powerToDb(power(i-1)),b=powerToDb(power(i)),c=powerToDb(power(i+1)),denominator=a-2*b+c;
    const double delta=denominator<0?std::clamp(.5*(a-c)/denominator,-.5,.5):0,f=(i+delta)*df,distance=std::abs(std::log2(f/targetHz));
    if(distance<=maxOctaves)visit(SpectrumPeak{f,b-.25*(a-c)*delta,i},distance);
   }
  };
  double tallest=0;eachPeak([&](const SpectrumPeak& p,double){tallest=std::max(tallest,prominence(p.bin));});
  std::optional<SpectrumPeak> result;double nearest=maxOctaves;
  eachPeak([&](const SpectrumPeak& p,double distance){if(distance<=nearest&&prominence(p.bin)>=.5*tallest){nearest=distance;result=p;}});
  return result;
 }
};
// Overlapping windows of a continuous sample stream. A gap (including overflow) restarts filling.
template<std::size_t Channels> class HopFrames {
 std::array<std::vector<float>,Channels> ring_,frame_;
 std::size_t size_,hop_,write_=0,filled_=0,sinceFrame_=0;std::uint64_t expected_=0;bool started_=false;
public:
 HopFrames(std::size_t n,std::size_t hop):size_(n),hop_(hop){if(!hop||hop>n)throw std::invalid_argument("hop");for(auto& x:ring_)x.resize(n);for(auto& x:frame_)x.resize(n);}
 void reset() noexcept {write_=filled_=sinceFrame_=0;started_=false;}
 // onFrame(exclusive end sample index, windows) returns false to reject the frame, which restarts filling as well.
 template<class OnFrame> bool push(const std::array<const float*,Channels>& samples,std::size_t count,std::uint64_t firstSample,OnFrame&& onFrame){
  if(count>UINT64_MAX-firstSample)return false;
  if(!count)return true;
  for(const auto* x:samples)if(!x)return false;
  if(!started_||firstSample!=expected_){reset();started_=true;}
  for(std::size_t i=0;i<count;++i){
   for(std::size_t c=0;c<Channels;++c){if(!std::isfinite(samples[c][i])){reset();return false;}ring_[c][write_]=samples[c][i];}
   write_=(write_+1)%size_;
   bool emit=false;if(filled_<size_){++filled_;emit=filled_==size_;}else emit=++sinceFrame_>=hop_;
   if(!emit)continue;
   sinceFrame_=0;
   for(std::size_t c=0;c<Channels;++c)std::copy_n(ring_[c].begin(),write_,std::copy(ring_[c].begin()+static_cast<std::ptrdiff_t>(write_),ring_[c].end(),frame_[c].begin()));
   if(!onFrame(firstSample+i+1,frame_)){reset();return false;}
  }
  expected_=firstSample+count;return true;
 }
};
// Windowed stream on analysis worker, not audio callback. Gaps discard incomplete windows.
class SpectrumStream {
 SpectrumAnalyzer analyzer_;HopFrames<1> frames_;std::vector<double> amplitudes_,powers_;
public:
 SpectrumStream(std::size_t n,std::size_t hop,WindowFunction w=WindowFunction::Hann):analyzer_(n,w),frames_(n,hop),amplitudes_(analyzer_.bins()),powers_(analyzer_.bins()){}
 void reset() noexcept {frames_.reset();}
 // Callback receives exclusive end sample index, coherent amplitudes, mean-square powers, bins.
 // Callback must not retain pointers beyond its invocation.
 template<class Callback> bool push(const float* samples,std::size_t count,std::uint64_t firstSample,Callback&& onFrame){
  return frames_.push({samples},count,firstSample,[&](std::uint64_t end,const auto& frame){
   if(!analyzer_.analyzeFrame(frame[0].data(),frame[0].size(),amplitudes_.data(),powers_.data(),amplitudes_.size()))return false;
   onFrame(end,amplitudes_.data(),powers_.data(),amplitudes_.size());return true;
  });
 }
};
// The same stream for a stereo pair, with one transform per frame. Callback: end sample index, left bins, right bins, count.
class SpectrumPairStream {
 SpectrumAnalyzer analyzer_;HopFrames<2> frames_;std::vector<std::complex<double>> left_,right_;
public:
 SpectrumPairStream(std::size_t n,std::size_t hop,WindowFunction w=WindowFunction::Hann):analyzer_(n,w),frames_(n,hop),left_(analyzer_.bins()),right_(analyzer_.bins()){}
 const SpectrumAnalyzer& analyzer()const noexcept{return analyzer_;}
 void reset() noexcept {frames_.reset();}
 template<class Callback> bool push(const float* left,const float* right,std::size_t count,std::uint64_t firstSample,Callback&& onFrame){
  return frames_.push({left,right},count,firstSample,[&](std::uint64_t end,const auto& frame){
   if(!analyzer_.analyzePair(frame[0].data(),frame[1].data(),frame[0].size(),left_.data(),right_.data(),left_.size()))return false;
   onFrame(end,static_cast<const std::complex<double>*>(left_.data()),static_cast<const std::complex<double>*>(right_.data()),left_.size());return true;
  });
 }
};
}

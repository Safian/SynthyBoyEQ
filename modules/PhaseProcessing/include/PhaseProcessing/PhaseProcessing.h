#pragma once
#include <FFT/FFT.h>
#include <array>
#include <optional>
#include <vector>
#include <cmath>
#include <algorithm>
#include <utility>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace synthyboy::dsp {
namespace phase_detail {
// The first block of taps is streamed directly. The tail starts one block
// later, so its overlap-add is ready before the corresponding output is due.
class FIRPartitionedTail {
 using Complex=std::complex<float>;
public:
 static constexpr std::size_t blockSize=64;
private:
 using Spectrum=std::array<Complex,blockSize+1>;
 RealFFT32 fft_{2*blockSize};
 std::vector<Spectrum> coefficients_,history_;
 std::array<Complex,blockSize> packed_{};
 Spectrum summed_{};
 std::array<float,blockSize> output_{},overlap_{};
 std::size_t pos_=0,writeBlock_=0;

 void finishBlock()noexcept{
  std::fill(packed_.begin()+blockSize/2,packed_.end(),Complex{});
  fft_.forward(packed_.data(),history_[writeBlock_].data());
  summed_.fill({});
  auto row=writeBlock_;
  for(const auto& filter:coefficients_){
   const auto& input=history_[row];
   std::size_t bin=0;
#if defined(__ARM_NEON) || defined(__aarch64__)
   const auto* in=reinterpret_cast<const float*>(input.data());
   const auto* fl=reinterpret_cast<const float*>(filter.data());
   auto* out=reinterpret_cast<float*>(summed_.data());
   for(;bin+4<=blockSize;bin+=4){
    const auto a=vld2q_f32(in+2*bin),b=vld2q_f32(fl+2*bin);
    auto acc=vld2q_f32(out+2*bin);
    acc.val[0]=vmlaq_f32(acc.val[0],a.val[0],b.val[0]);
    acc.val[0]=vmlsq_f32(acc.val[0],a.val[1],b.val[1]);
    acc.val[1]=vmlaq_f32(acc.val[1],a.val[0],b.val[1]);
    acc.val[1]=vmlaq_f32(acc.val[1],a.val[1],b.val[0]);
    vst2q_f32(out+2*bin,acc);
   }
#endif
   for(;bin<filter.size();++bin){
    const auto a=input[bin],b=filter[bin];
    summed_[bin]+=Complex{a.real()*b.real()-a.imag()*b.imag(),
                         a.real()*b.imag()+a.imag()*b.real()};
   }
   row=row?row-1:history_.size()-1;
  }
  fft_.inverse(summed_.data(),packed_.data());
  for(std::size_t i=0;i<blockSize/2;++i){
   output_[2*i]=packed_[i].real()+overlap_[2*i];
   output_[2*i+1]=packed_[i].imag()+overlap_[2*i+1];
   overlap_[2*i]=packed_[i+blockSize/2].real();
   overlap_[2*i+1]=packed_[i+blockSize/2].imag();
  }
  ++writeBlock_;
  if(writeBlock_==history_.size())writeBlock_=0;
 }
public:
 explicit FIRPartitionedTail(const std::vector<double>& coefficients)
  :coefficients_((coefficients.size()-1)/blockSize),history_(coefficients_.size()){
  for(std::size_t part=0;part<coefficients_.size();++part){
   packed_.fill({});
   const auto first=(part+1)*blockSize;
   const auto length=std::min(blockSize,coefficients.size()-first);
   for(std::size_t i=0;i<length;++i){
    if(i&1)packed_[i/2].imag(static_cast<float>(coefficients[first+i]));
    else packed_[i/2].real(static_cast<float>(coefficients[first+i]));
   }
   fft_.forward(packed_.data(),coefficients_[part].data());
  }
 }
 void reset()noexcept{
  for(auto& spectrum:history_)spectrum.fill({});
  output_.fill(0.f);overlap_.fill(0.f);
  pos_=writeBlock_=0;
 }
 double process(double input)noexcept{
  const auto output=output_[pos_];
  const auto in=static_cast<float>(input);
  if(pos_&1)packed_[pos_/2].imag(in);
  else packed_[pos_/2].real(in);
  if(++pos_==blockSize){finishBlock();pos_=0;}
  return output;
 }
};

template<bool Symmetric> class FIRConvolver {
 std::vector<double> h_{1.},history_{0.,0.};
 std::vector<float> h32_{1.f},history32_{0.f,0.f};
 std::optional<FIRPartitionedTail> tail_;
 std::size_t pos_=0,extremeSamplesLeft_=0;

 double direct(const double* samples,std::size_t length)const noexcept{
  double output=0.;
  for(std::size_t i=0;i<length;++i)output+=h_[i]*samples[i];
  return output;
 }
 double head(const float* samples)const noexcept{
#if defined(__ARM_NEON) || defined(__aarch64__)
  float32x4_t acc=vdupq_n_f32(0.f);
  for(std::size_t i=0;i<FIRPartitionedTail::blockSize;i+=4)
   acc=vmlaq_f32(acc,vld1q_f32(h32_.data()+i),vld1q_f32(samples+i));
  const float32x2_t sum2=vadd_f32(vget_low_f32(acc),vget_high_f32(acc));
  return vget_lane_f32(vpadd_f32(sum2,sum2),0);
#else
  float a=0.f,b=0.f,c=0.f,d=0.f;
  for(std::size_t i=0;i<FIRPartitionedTail::blockSize;i+=4){
   a+=h32_[i]*samples[i];b+=h32_[i+1]*samples[i+1];
   c+=h32_[i+2]*samples[i+2];d+=h32_[i+3]*samples[i+3];
  }
  return (a+b)+(c+d);
#endif
 }
 double folded(const float* samples)const noexcept{
  const auto middle=h32_.size()/2;
  const auto* oldest=samples+h32_.size()-1;
  std::size_t i=0;
#if defined(__ARM_NEON) || defined(__aarch64__)
  float32x4_t acc=vdupq_n_f32(0.f);
  for(;i+3<middle;i+=4){
   auto rev=vld1q_f32(oldest-i-3);
   rev=vrev64q_f32(rev);rev=vextq_f32(rev,rev,2);
   acc=vmlaq_f32(acc,vld1q_f32(h32_.data()+i),vaddq_f32(vld1q_f32(samples+i),rev));
  }
  const float32x2_t sum2=vadd_f32(vget_low_f32(acc),vget_high_f32(acc));
  float output=vget_lane_f32(vpadd_f32(sum2,sum2),0);
#else
  float first=0.f,second=0.f,third=0.f,fourth=0.f;
  for(;i+3<middle;i+=4){
   first+=h32_[i]*(samples[i]+*(oldest-i));
   second+=h32_[i+1]*(samples[i+1]+*(oldest-(i+1)));
   third+=h32_[i+2]*(samples[i+2]+*(oldest-(i+2)));
   fourth+=h32_[i+3]*(samples[i+3]+*(oldest-(i+3)));
  }
  float output=(first+second)+(third+fourth);
#endif
  for(;i<middle;++i)output+=h32_[i]*(samples[i]+*(oldest-i));
  return output+h32_[middle]*samples[middle];
 }
public:
 bool replace(std::vector<double> h){
  if(h.empty())return false;
  for(double coefficient:h)if(!std::isfinite(coefficient))return false;
  std::vector<double> history(2*h.size());
  std::optional<FIRPartitionedTail> tail;
  if(h.size()>=511)tail.emplace(h);
  std::vector<float> h32(h.begin(),h.end());
  std::vector<float> history32(2*h.size());
  h_=std::move(h);history_=std::move(history);tail_=std::move(tail);
  h32_=std::move(h32);history32_=std::move(history32);
  pos_=extremeSamplesLeft_=0;
  return true;
 }
 const std::vector<double>& coefficients()const noexcept{return h_;}
 void reset()noexcept{
  std::fill(history_.begin(),history_.end(),0.);
  std::fill(history32_.begin(),history32_.end(),0.f);
  if(tail_)tail_->reset();
  pos_=extremeSamplesLeft_=0;
 }
 double process(double x)noexcept{
  const auto size=h_.size();
  pos_=pos_?pos_-1:size-1;
  // The mirrored ring exposes one contiguous span ordered newest to oldest.
  const auto input=std::isfinite(x)?x:0.;
  history_[pos_]=history_[pos_+size]=input;
  history32_[pos_]=history32_[pos_+size]=static_cast<float>(input);
  const auto* samples=history_.data()+pos_;
  const auto* samples32=history32_.data()+pos_;
  if(tail_){
   // Protect the spectral delay line from overflow with very large finite API inputs.
   const bool extreme=std::abs(input)>1e15;
   if(extreme)extremeSamplesLeft_=size;
   const auto delayed=tail_->process(extreme?0.:input);
    if(!extremeSamplesLeft_){
     const auto output=head(samples32)+delayed;
     if(std::isfinite(output))return output;
     tail_->reset();
    }else --extremeSamplesLeft_;
   const auto output=direct(samples,size);
   return std::isfinite(output)?output:0.;
  }
  if constexpr(Symmetric){
   const auto output=folded(samples32);
   if(std::isfinite(output))return output;
   // Pairing can overflow before multiplication for extreme finite inputs.
  }
  const auto output=direct(samples,size);
  return std::isfinite(output)?output:0.;
 }
};
inline bool validMagnitude(const std::vector<double>& magnitude,std::size_t taps)noexcept{
 if(magnitude.size()<3||magnitude.size()>32769||taps<1||taps>4095)return false;
 const auto n=(magnitude.size()-1)*2;if((n&(n-1))||taps>=n)return false;
 for(double a:magnitude)if(!std::isfinite(a)||a<0||a>1000)return false;
 return true;
}
}
// Odd symmetric FIR designed from a sampled, nonnegative magnitude target.
class LinearPhaseFIR {
 phase_detail::FIRConvolver<true> convolver_;
public:
 bool configure(const std::vector<double>& magnitude,std::size_t taps){
  if(!(taps&1)||!phase_detail::validMagnitude(magnitude,taps))return false;
  const auto n=(magnitude.size()-1)*2;FFT fft(n);std::vector<std::complex<double>> bins(n);
  for(std::size_t k=0;k<magnitude.size();++k)bins[k]=magnitude[k];
  for(std::size_t k=1;k<n/2;++k)bins[n-k]=bins[k];
  fft.transform(bins.data(),n,true);std::vector<double> next(taps);const auto m=taps/2;const double pi=3.14159265358979323846;
  next[m]=bins[0].real();for(std::size_t k=1;k<=m;++k){const double w=.5+.5*std::cos(pi*k/(m+1));next[m-k]=next[m+k]=bins[k].real()*w;}
  return convolver_.replace(std::move(next));
 }
 std::size_t latency()const noexcept{return coefficients().size()/2;}
 const std::vector<double>& coefficients()const noexcept{return convolver_.coefficients();}
 void reset()noexcept{convolver_.reset();}
 double process(double x)noexcept{return convolver_.process(x);}
};
// Causal cepstral minimum-phase candidate; finite truncation approximates the target.
// This does not claim exact minimum phase after truncation or a proprietary Natural Phase algorithm.
class MinimumPhaseFIR {
 phase_detail::FIRConvolver<false> convolver_;
public:
 bool configure(const std::vector<double>& magnitude,std::size_t taps){
  if(!phase_detail::validMagnitude(magnitude,taps))return false;
  const auto n=(magnitude.size()-1)*2;FFT fft(n);std::vector<std::complex<double>> bins(n);
  constexpr double floor=1e-8;
  for(std::size_t k=0;k<magnitude.size();++k)bins[k]=std::log(std::max(floor,magnitude[k]));
  for(std::size_t k=1;k<n/2;++k)bins[n-k]=bins[k];
  fft.transform(bins.data(),n,true);
  bins[0]=bins[0].real();bins[n/2]=bins[n/2].real();
  for(std::size_t k=1;k<n/2;++k)bins[k]=2*bins[k].real();
  for(std::size_t k=n/2+1;k<n;++k)bins[k]=0;
  fft.transform(bins.data(),n);for(auto& b:bins)b=std::exp(b);
  fft.transform(bins.data(),n,true);std::vector<double> next(taps);
  // Truncate only the causal tail. The time-zero coefficient remains untouched.
  for(std::size_t k=0;k<taps;++k)next[k]=bins[k].real();
  return convolver_.replace(std::move(next));
 }
 // No fixed lookahead or centered impulse delay; frequency-dependent group delay remains.
 std::size_t latency()const noexcept{return 0;}
 const std::vector<double>& coefficients()const noexcept{return convolver_.coefficients();}
 void reset()noexcept{convolver_.reset();}
 double process(double x)noexcept{return convolver_.process(x);}
};
}

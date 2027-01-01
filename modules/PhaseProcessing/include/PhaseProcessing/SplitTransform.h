#pragma once
#include <FFT/FFT.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>
namespace synthyboy::dsp {
// The part of a long transform that a short FIR needs, as many transforms of at most 4096 points: every D-th bin belongs to a signal
// of n/D samples (the pruned FFT of fftw.org/pruned.html), and that one is split once more by the same step. It takes no less
// arithmetic than the long transform, but touches a tenth of the memory: a filter is designed while audio runs on another core of the
// same second-level cache, and a transform that turns that cache over slows every callback down.
class SplitTransform {
 using H=std::complex<double>;
 static constexpr double turn=6.2831853071795864769;
 static constexpr std::size_t most=4096;
 std::size_t n_,length_,step_,split_;
 FFT fft_;std::vector<H> work_;
 static std::size_t cover(std::size_t samples)noexcept{std::size_t l=2;while(l<samples)l*=2;return l;}
 static H times(H a,H b)noexcept{return {a.real()*b.real()-a.imag()*b.imag(),a.real()*b.imag()+a.imag()*b.real()};}
 // visit(i, exp(2 pi i (first + i*by) / n)) for i < count.
 template<class Visit> void turns(std::ptrdiff_t first,std::ptrdiff_t by,std::size_t count,Visit visit)const{
  const auto n=std::ptrdiff_t(n_);const auto at=[&](std::ptrdiff_t k){return std::polar(1.,turn*double(((k%n)+n)%n)/double(n));};
  const H next=at(by);H w=1.;
  for(std::size_t i=0;i<count;++i){w=i%64?times(w,next):at(first+std::ptrdiff_t(i)*by);visit(i,w);}
 }
public:
 // Transforms of length n, a power of two up to 65536, of real signals of up to `samples`<=n samples.
 SplitTransform(std::size_t n,std::size_t samples):n_(n),length_(cover(samples)),step_(n/length_),split_(length_/std::min(length_,most)),fft_(length_/split_),work_(length_/split_){}
 // Inverse transform of a real signal from its bins 0 to n/2, `at(bin)`, for the samples `first` to `first+count`, count<=samples.
 template<class At> void inverse(At at,std::ptrdiff_t first,std::size_t count,double* out){
  const std::size_t size=work_.size();const auto length=std::ptrdiff_t(length_),split=std::ptrdiff_t(split_);
  const auto bin=[&](std::size_t b)->H{return b<=n_/2?H(at(b)):std::conj(H(at(n_-b)));};
  std::fill_n(out,count,0.);
  // Bins of offset m and of offset step-m are conjugates of each other.
  for(std::size_t m=0;m<=step_/2;++m)for(std::size_t r=0;r<split_;++r){
   std::array<H,65536/most> other{};for(std::size_t q=1;q<split_;++q)other[q]=std::polar(1.,turn*double(r*q%split_)/double(split_));
   turns(0,std::ptrdiff_t(r*step_),size,[&](std::size_t k,H w){
    H sum=bin(m+step_*k);
    for(std::size_t q=1;q<split_;++q)sum+=times(bin(m+step_*(k+q*size)),other[q]);
    work_[k]=times(sum,w);
   });
   fft_.transform(work_.data(),size,true);
   const double scale=(m==0||2*m==step_?1.:2.)*double(size)/double(n_);
   const std::size_t start=std::size_t(((std::ptrdiff_t(r)-first)%split+split)%split);   // the first sample of this part
   if(start<count)turns((first+std::ptrdiff_t(start))*std::ptrdiff_t(m),split*std::ptrdiff_t(m),(count-start+split_-1)/split_,[&](std::size_t i,H w){
    const std::size_t s=start+i*split_;const auto j=std::size_t((((first+std::ptrdiff_t(s))%length+length)%length))/split_;
    out[s]+=scale*(work_[j].real()*w.real()-work_[j].imag()*w.imag());
   });
  }
 }
 // The bins `bins[i]`<=n/2 of the transform of h, which starts at sample 0.
 void forward(const float* h,std::size_t samples,const std::vector<std::size_t>& bins,H* out){
  const std::size_t size=work_.size();
  std::fill_n(out,bins.size(),H{});
  for(std::size_t m=0;m<=step_/2;++m)for(std::size_t r=0;r<split_;++r){
   turns(-std::ptrdiff_t(r*m),-std::ptrdiff_t(split_*m),size,[&](std::size_t j,H w){const std::size_t s=split_*j+r;work_[j]=s<samples?w*double(h[s]):H{};});
   fft_.transform(work_.data(),size);
   for(std::size_t i=0;i<bins.size();++i){
    const std::size_t offset=bins[i]%step_;const bool mirrored=offset!=m;
    if(mirrored&&offset!=step_-m)continue;
    const std::size_t k=(mirrored?n_-bins[i]:bins[i])/step_;
    const H part=times(work_[k%size],std::polar(1.,-turn*double(r*k%length_)/double(length_)));
    out[i]+=mirrored?std::conj(part):part;
   }
  }
 }
};
}

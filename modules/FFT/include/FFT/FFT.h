#pragma once
#include <complex>
#include <cmath>
#include <vector>
#include <cstddef>
#include <stdexcept>
#include <algorithm>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace synthyboy::dsp {
class FFT {
 friend class RealFFT;
 std::size_t n_;
 std::vector<std::complex<double>> twiddles_;
 std::vector<std::size_t> reversed_;

 using Complex=std::complex<double>;

 template<bool Inverse>
 static Complex multiply(Complex bin,Complex twiddle)noexcept{
  const double real=twiddle.real(),imag=Inverse?-twiddle.imag():twiddle.imag();
  return {bin.real()*real-bin.imag()*imag,bin.real()*imag+bin.imag()*real};
 }
 template<bool Inverse,bool Normalize=false>
 static void radixFour(Complex* a,Complex* b,Complex* c,Complex* d,
                       Complex wn,Complex wn2,Complex wn3,double scale)noexcept{
  const auto left=*a, even=multiply<Inverse>(*b,wn2),right=multiply<Inverse>(*c,wn),odd=multiply<Inverse>(*d,wn3);
  const auto sum=left+even,difference=left-even;
  const auto high=right+odd,shifted=right-odd;
  const Complex quarterTurn=Inverse?Complex{-shifted.imag(),shifted.real()}:Complex{shifted.imag(),-shifted.real()};
  *a=sum+high;*c=sum-high;
  *b=difference+quarterTurn;*d=difference-quarterTurn;
  if constexpr(Normalize){*a*=scale;*b*=scale;*c*=scale;*d*=scale;}
 }
 template<bool Inverse>
 void run(Complex* samples)const noexcept{
  for(std::size_t i=0;i<n_;++i)
   if(i<reversed_[i])std::swap(samples[i],samples[reversed_[i]]);
  runReversed<Inverse>(samples);
 }
 template<bool Inverse,bool Normalize=false>
 void radixFourLanes(Complex* samples,std::size_t completed,std::size_t stride,
                     std::size_t first,std::size_t end,double scale=1.)const noexcept{
  auto* a=samples;
  auto* b=a+completed;
  auto* c=b+completed;
  auto* d=c+completed;
  if(first==0){
   // The first lane has unit twiddles in both fused radix-two stages.
   const auto left=*a+*b,difference=*a-*b,right=*c+*d,odd=*c-*d;
   const Complex quarterTurn=Inverse?Complex{-odd.imag(),odd.real()}:Complex{odd.imag(),-odd.real()};
   *a=left+right;*c=left-right;
   *b=difference+quarterTurn;*d=difference-quarterTurn;
   if constexpr(Normalize){*a*=scale;*b*=scale;*c*=scale;*d*=scale;}
   first=1;
  }
  for(std::size_t j=first,k=first*stride;j<end;++j,k+=stride)
   radixFour<Inverse,Normalize>(a+j,b+j,c+j,d+j,twiddles_[k],twiddles_[2*k],twiddles_[3*k],scale);
 }
 template<bool Inverse>
 std::size_t runFourStages(Complex* samples,std::size_t lastWidth,std::size_t completed=1)const noexcept{
  for(;completed<=lastWidth/4;completed*=4){
   const auto width=4*completed,stride=n_/width;
   for(std::size_t start=0;start<n_;start+=width)
    radixFourLanes<Inverse>(samples+start,completed,stride,0,completed);
  }
  return completed;
 }
 template<bool Inverse>
 void runReversed(Complex* samples,std::size_t firstWidth=1)const noexcept{
  const auto completed=runFourStages<Inverse>(samples,n_,firstWidth);
  if(completed<n_){
   for(std::size_t i=0;i<completed;++i){
    const auto a=samples[i],b=multiply<Inverse>(samples[i+completed],twiddles_[i]);
    samples[i]=a+b;samples[i+completed]=a-b;
   }
  }
  if constexpr(Inverse){
   const double scale=1./static_cast<double>(n_);
   for(std::size_t i=0;i<n_;++i)samples[i]*=scale;
  }
 }
 // In these two radix-four stages, each column is independent. A column
 // finishes the corresponding packed sample in all sixteen output rows.
 void finishInverseColumns(Complex* samples,std::size_t first,std::size_t end)const noexcept{
  const auto columns=n_/16;
  const auto rowGroup=4*columns;
  for(std::size_t base=0;base<n_;base+=rowGroup)
   radixFourLanes<true>(samples+base,columns,4,first,end);
  const double scale=1./static_cast<double>(n_);
  for(std::size_t row=0;row<rowGroup;row+=columns)
   radixFourLanes<true,true>(samples,rowGroup,1,row+first,row+end,scale);
 }
 std::size_t reversed(std::size_t i)const noexcept{return reversed_[i];}
public:
 explicit FFT(std::size_t n):n_(n){
  if(n<2||n>65536||(n&(n-1)))throw std::invalid_argument("FFT length");
  twiddles_.resize(n/2+n/4);
  reversed_.resize(n);
  for(std::size_t i=0;i<twiddles_.size();++i)twiddles_[i]=std::polar(1.,-6.2831853071795864769*i/n);
  for(std::size_t i=1;i<n;++i)reversed_[i]=(reversed_[i>>1]>>1)|((i&1)*(n>>1));
 }
 bool transform(std::complex<double>* samples,std::size_t n,bool inverse=false) const noexcept {
  if(!samples||n!=n_)return false;
  if(inverse)run<true>(samples);else run<false>(samples);
  return true;
 }
};

// Packs x[2j] + i*x[2j+1] into N/2 complex samples. Bins and packed
// storage must be distinct. The half spectrum includes DC and Nyquist.
class RealFFT {
 using Complex=std::complex<double>;
 std::size_t half_;
 FFT fft_;
 std::vector<Complex> rotation_;
 template<bool Inverse>
 void splitPairs(const Complex* in,Complex* out)const noexcept{
  for(std::size_t k=1;k<half_/2;++k){
   const auto a=in[k],b=in[half_-k];
   const double er=.5*(a.real()+b.real()),ei=.5*(a.imag()-b.imag());
   const double dr=.5*(a.real()-b.real()),di=.5*(a.imag()+b.imag());
   const auto w=rotation_[k];
   const double wi=Inverse?-w.imag():w.imag();
   const double tr=w.real()*dr-wi*di,ti=w.real()*di+wi*dr;
   if constexpr(Inverse){
    out[fft_.reversed(k)]={er+tr,ei+ti};
    out[fft_.reversed(half_-k)]={er-tr,ti-ei};
   }else{
    out[k]={er+tr,ei+ti};
    out[half_-k]={er-tr,ti-ei};
   }
  }
  out[Inverse?fft_.reversed(half_/2):half_/2]=std::conj(in[half_/2]);
 }
public:
 explicit RealFFT(std::size_t n):half_(n/2),fft_(half_),rotation_(half_/2){
  if((n&1)||n>65536)throw std::invalid_argument("real FFT length");
  for(std::size_t k=1;k<half_/2;++k){
   const double angle=6.2831853071795864769*k/n;
   // -i W[k], where W[k] = exp(-2 pi i k / N).
   rotation_[k]={-std::sin(angle),-std::cos(angle)};
  }
 }
 void forward(Complex* packed,Complex* bins)const noexcept{
  fft_.transform(packed,half_);
  splitOutput(packed,bins);
 }
 // The caller can place complete input groups in bit-reversed order.
 std::size_t packedIndexForReversed(std::size_t i)const noexcept{return fft_.reversed(i);}
 // The caller supplies natural offsets k, k+N/2, k+N/4, k+3N/4
 // in a contiguous bit-reversed group.
 void prepareForwardGroup(Complex* group,Complex a,Complex b,Complex c,Complex d)const noexcept{
  group[0]=a;group[1]=b;group[2]=c;group[3]=d;
  fft_.radixFourLanes<false>(group,1,half_/4,0,1);
 }
 void prepareForwardNextGroup(Complex* group)const noexcept{
  fft_.radixFourLanes<false>(group,4,half_/16,0,4);
 }
 // The forward real split consumes and writes complementary bins as a
 // pair. Keep DC before either DC or Nyquist is written to the same buffer.
 void forwardPreparedInPlace(Complex* bins,std::size_t lanes)const noexcept{
  fft_.runReversed<false>(bins,lanes);
  const auto dc=bins[0];
  bins[0]=dc.real()+dc.imag();
  bins[half_]=dc.real()-dc.imag();
  splitPairs<false>(bins,bins);
 }
private:
 void splitOutput(const Complex* packed,Complex* bins)const noexcept{
  bins[0]=packed[0].real()+packed[0].imag();
  bins[half_]=packed[0].real()-packed[0].imag();
  splitPairs<false>(packed,bins);
 }
 void packInverse(const Complex* bins,Complex* packed)const noexcept{
  packed[0]={.5*(bins[0].real()+bins[half_].real()),.5*(bins[0].real()-bins[half_].real())};
  splitPairs<true>(bins,packed);
 }
public:
 void inverse(const Complex* bins,Complex* packed)const noexcept{
  packInverse(bins,packed);
  fft_.runReversed<true>(packed);
 }
 // Enabled for the 8192-sample spectral frame. The packed transform has six
 // radix-four stages. The first four run at the hop and the last two run by
 // column as the first output row becomes due.
 std::size_t inverseColumnCount()const noexcept{return half_==4096?half_/16:0;}
 void beginInverse(const Complex* bins,Complex* packed)const noexcept{
  const auto columns=inverseColumnCount();
  if(columns==0){inverse(bins,packed);return;}
  packInverse(bins,packed);
  fft_.runFourStages<true>(packed,columns);
 }
 // Each column in [first, end) must be finished once, before reading it
 // from any output row. Smaller frame sizes use the complete inverse.
 void finishInverseColumns(Complex* packed,std::size_t first,std::size_t end)const noexcept{
  if(first<end&&end<=inverseColumnCount())fft_.finishInverseColumns(packed,first,end);
 }
};

class FFT32 {
 friend class RealFFT32;
 std::size_t n_;
 std::vector<std::complex<float>> twiddles_;
 std::vector<std::size_t> reversed_;

 using Complex=std::complex<float>;

 template<bool Inverse>
 static Complex multiply(Complex bin,Complex twiddle)noexcept{
  const float real=twiddle.real(),imag=Inverse?-twiddle.imag():twiddle.imag();
  return {bin.real()*real-bin.imag()*imag,bin.real()*imag+bin.imag()*real};
 }
 template<bool Inverse,bool Normalize=false>
 static void radixFour(Complex* a,Complex* b,Complex* c,Complex* d,
                       Complex wn,Complex wn2,Complex wn3,float scale)noexcept{
  const auto left=*a, even=multiply<Inverse>(*b,wn2),right=multiply<Inverse>(*c,wn),odd=multiply<Inverse>(*d,wn3);
  const auto sum=left+even,difference=left-even;
  const auto high=right+odd,shifted=right-odd;
  const Complex quarterTurn=Inverse?Complex{-shifted.imag(),shifted.real()}:Complex{shifted.imag(),-shifted.real()};
  *a=sum+high;*c=sum-high;
  *b=difference+quarterTurn;*d=difference-quarterTurn;
  if constexpr(Normalize){*a*=scale;*b*=scale;*c*=scale;*d*=scale;}
 }
 template<bool Inverse>
 void run(Complex* samples)const noexcept{
  for(std::size_t i=0;i<n_;++i)
   if(i<reversed_[i])std::swap(samples[i],samples[reversed_[i]]);
  runReversed<Inverse>(samples);
 }
 template<bool Inverse,bool Normalize=false>
 void radixFourLanes(Complex* samples,std::size_t completed,std::size_t stride,
                     std::size_t first,std::size_t end,float scale=1.f)const noexcept{
  auto* a=samples;
  auto* b=a+completed;
  auto* c=b+completed;
  auto* d=c+completed;
  if(first==0){
   // The first lane has unit twiddles in both fused radix-two stages.
   const auto left=*a+*b,difference=*a-*b,right=*c+*d,odd=*c-*d;
   const Complex quarterTurn=Inverse?Complex{-odd.imag(),odd.real()}:Complex{odd.imag(),-odd.real()};
   *a=left+right;*c=left-right;
   *b=difference+quarterTurn;*d=difference-quarterTurn;
   if constexpr(Normalize){*a*=scale;*b*=scale;*c*=scale;*d*=scale;}
   first=1;
  }
  std::size_t j=first,k=first*stride;
#if defined(__ARM_NEON) || defined(__aarch64__)
  for(;j+4<=end;j+=4,k+=4*stride){
   float w1[8],w2[8],w3[8];
   for(int l=0;l<4;++l){
    const auto t1=twiddles_[k+l*stride],t2=twiddles_[2*(k+l*stride)],t3=twiddles_[3*(k+l*stride)];
    w1[l]=t1.real();w1[4+l]=Inverse?-t1.imag():t1.imag();
    w2[l]=t2.real();w2[4+l]=Inverse?-t2.imag():t2.imag();
    w3[l]=t3.real();w3[4+l]=Inverse?-t3.imag():t3.imag();
   }
   const float32x4_t w1r=vld1q_f32(w1),w1i=vld1q_f32(w1+4),w2r=vld1q_f32(w2),w2i=vld1q_f32(w2+4),w3r=vld1q_f32(w3),w3i=vld1q_f32(w3+4);
   auto* pa=reinterpret_cast<float*>(a+j);auto* pb=reinterpret_cast<float*>(b+j);
   auto* pc=reinterpret_cast<float*>(c+j);auto* pd=reinterpret_cast<float*>(d+j);
   const float32x4x2_t va=vld2q_f32(pa),vb=vld2q_f32(pb),vc=vld2q_f32(pc),vd=vld2q_f32(pd);
   // even=b*w2, right=c*w1, odd=d*w3
   const float32x4_t er=vmlsq_f32(vmulq_f32(vb.val[0],w2r),vb.val[1],w2i),ei=vmlaq_f32(vmulq_f32(vb.val[0],w2i),vb.val[1],w2r);
   const float32x4_t rr=vmlsq_f32(vmulq_f32(vc.val[0],w1r),vc.val[1],w1i),ri=vmlaq_f32(vmulq_f32(vc.val[0],w1i),vc.val[1],w1r);
   const float32x4_t orr=vmlsq_f32(vmulq_f32(vd.val[0],w3r),vd.val[1],w3i),oi=vmlaq_f32(vmulq_f32(vd.val[0],w3i),vd.val[1],w3r);
   const float32x4_t sr=vaddq_f32(va.val[0],er),si=vaddq_f32(va.val[1],ei);
   const float32x4_t dfr=vsubq_f32(va.val[0],er),dfi=vsubq_f32(va.val[1],ei);
   const float32x4_t hr=vaddq_f32(rr,orr),hi=vaddq_f32(ri,oi);
   const float32x4_t shr=vsubq_f32(rr,orr),shi=vsubq_f32(ri,oi);
   const float32x4_t qr=Inverse?vnegq_f32(shi):shi,qi=Inverse?shr:vnegq_f32(shr);
   float32x4x2_t oa{{vaddq_f32(sr,hr),vaddq_f32(si,hi)}},oc{{vsubq_f32(sr,hr),vsubq_f32(si,hi)}};
   float32x4x2_t ob{{vaddq_f32(dfr,qr),vaddq_f32(dfi,qi)}},od{{vsubq_f32(dfr,qr),vsubq_f32(dfi,qi)}};
   if constexpr(Normalize){
    const float32x4_t sc=vdupq_n_f32(scale);
    oa.val[0]=vmulq_f32(oa.val[0],sc);oa.val[1]=vmulq_f32(oa.val[1],sc);
    ob.val[0]=vmulq_f32(ob.val[0],sc);ob.val[1]=vmulq_f32(ob.val[1],sc);
    oc.val[0]=vmulq_f32(oc.val[0],sc);oc.val[1]=vmulq_f32(oc.val[1],sc);
    od.val[0]=vmulq_f32(od.val[0],sc);od.val[1]=vmulq_f32(od.val[1],sc);
   }
   vst2q_f32(pa,oa);vst2q_f32(pb,ob);vst2q_f32(pc,oc);vst2q_f32(pd,od);
  }
#endif
  for(;j<end;++j,k+=stride)
   radixFour<Inverse,Normalize>(a+j,b+j,c+j,d+j,twiddles_[k],twiddles_[2*k],twiddles_[3*k],scale);
 }
 template<bool Inverse>
 std::size_t runFourStages(Complex* samples,std::size_t lastWidth,std::size_t completed=1)const noexcept{
  for(;completed<=lastWidth/4;completed*=4){
   const auto width=4*completed,stride=n_/width;
   for(std::size_t start=0;start<n_;start+=width)
    radixFourLanes<Inverse>(samples+start,completed,stride,0,completed);
  }
  return completed;
 }
 template<bool Inverse>
 void runReversed(Complex* samples,std::size_t firstWidth=1)const noexcept{
  const auto completed=runFourStages<Inverse>(samples,n_,firstWidth);
  if(completed<n_){
   for(std::size_t i=0;i<completed;++i){
    const auto a=samples[i],b=multiply<Inverse>(samples[i+completed],twiddles_[i]);
    samples[i]=a+b;samples[i+completed]=a-b;
   }
  }
  if constexpr(Inverse){
   const float scale=1.f/static_cast<float>(n_);
   for(std::size_t i=0;i<n_;++i)samples[i]*=scale;
  }
 }
 // In these two radix-four stages, each column is independent. A column
 // finishes the corresponding packed sample in all sixteen output rows.
 void finishInverseColumns(Complex* samples,std::size_t first,std::size_t end)const noexcept{
  const auto columns=n_/16;
  const auto rowGroup=4*columns;
  for(std::size_t base=0;base<n_;base+=rowGroup)
   radixFourLanes<true>(samples+base,columns,4,first,end);
  const float scale=1.f/static_cast<float>(n_);
  for(std::size_t row=0;row<rowGroup;row+=columns)
   radixFourLanes<true,true>(samples,rowGroup,1,row+first,row+end,scale);
 }
 std::size_t reversed(std::size_t i)const noexcept{return reversed_[i];}
public:
 explicit FFT32(std::size_t n):n_(n){
  if(n<2||n>65536||(n&(n-1)))throw std::invalid_argument("FFT length");
  twiddles_.resize(n/2+n/4);
  reversed_.resize(n);
  for(std::size_t i=0;i<twiddles_.size();++i)twiddles_[i]=Complex(std::polar(1.,-6.2831853071795864769*i/n));
  for(std::size_t i=1;i<n;++i)reversed_[i]=(reversed_[i>>1]>>1)|((i&1)*(n>>1));
 }
 bool transform(std::complex<float>* samples,std::size_t n,bool inverse=false) const noexcept {
  if(!samples||n!=n_)return false;
  if(inverse)run<true>(samples);else run<false>(samples);
  return true;
 }
};

// Packs x[2j] + i*x[2j+1] into N/2 complex samples. Bins and packed
// storage must be distinct. The half spectrum includes DC and Nyquist.
class RealFFT32 {
 using Complex=std::complex<float>;
 std::size_t half_;
 FFT32 fft_;
 std::vector<Complex> rotation_;
 template<bool Inverse>
 void splitPairs(const Complex* in,Complex* out)const noexcept{
  for(std::size_t k=1;k<half_/2;++k){
   const auto a=in[k],b=in[half_-k];
   const float er=.5f*(a.real()+b.real()),ei=.5f*(a.imag()-b.imag());
   const float dr=.5f*(a.real()-b.real()),di=.5f*(a.imag()+b.imag());
   const auto w=rotation_[k];
   const float wi=Inverse?-w.imag():w.imag();
   const float tr=w.real()*dr-wi*di,ti=w.real()*di+wi*dr;
   if constexpr(Inverse){
    out[fft_.reversed(k)]={er+tr,ei+ti};
    out[fft_.reversed(half_-k)]={er-tr,ti-ei};
   }else{
    out[k]={er+tr,ei+ti};
    out[half_-k]={er-tr,ti-ei};
   }
  }
  out[Inverse?fft_.reversed(half_/2):half_/2]=std::conj(in[half_/2]);
 }
public:
 explicit RealFFT32(std::size_t n):half_(n/2),fft_(half_),rotation_(half_/2){
  if((n&1)||n>65536)throw std::invalid_argument("real FFT length");
  for(std::size_t k=1;k<half_/2;++k){
   const double angle=6.2831853071795864769*k/n;
   // -i W[k], where W[k] = exp(-2 pi i k / N).
   rotation_[k]={static_cast<float>(-std::sin(angle)),static_cast<float>(-std::cos(angle))};
  }
 }
 void forward(Complex* packed,Complex* bins)const noexcept{
  fft_.transform(packed,half_);
  splitOutput(packed,bins);
 }
 // The caller can place complete input groups in bit-reversed order.
 std::size_t packedIndexForReversed(std::size_t i)const noexcept{return fft_.reversed(i);}
 // The caller supplies natural offsets k, k+N/2, k+N/4, k+3N/4
 // in a contiguous bit-reversed group.
 void prepareForwardGroup(Complex* group,Complex a,Complex b,Complex c,Complex d)const noexcept{
  group[0]=a;group[1]=b;group[2]=c;group[3]=d;
  fft_.radixFourLanes<false>(group,1,half_/4,0,1);
 }
 void prepareForwardNextGroup(Complex* group)const noexcept{
  fft_.radixFourLanes<false>(group,4,half_/16,0,4);
 }
 // The forward real split consumes and writes complementary bins as a
 // pair. Keep DC before either DC or Nyquist is written to the same buffer.
 void forwardPreparedInPlace(Complex* bins,std::size_t lanes)const noexcept{
  fft_.runReversed<false>(bins,lanes);
  const auto dc=bins[0];
  bins[0]=dc.real()+dc.imag();
  bins[half_]=dc.real()-dc.imag();
  splitPairs<false>(bins,bins);
 }
private:
 void splitOutput(const Complex* packed,Complex* bins)const noexcept{
  bins[0]=packed[0].real()+packed[0].imag();
  bins[half_]=packed[0].real()-packed[0].imag();
  splitPairs<false>(packed,bins);
 }
 void packInverse(const Complex* bins,Complex* packed)const noexcept{
  packed[0]={.5f*(bins[0].real()+bins[half_].real()),.5f*(bins[0].real()-bins[half_].real())};
  splitPairs<true>(bins,packed);
 }
public:
 void inverse(const Complex* bins,Complex* packed)const noexcept{
  packInverse(bins,packed);
  fft_.runReversed<true>(packed);
 }
 // Enabled for the 8192-sample spectral frame. The packed transform has six
 // radix-four stages. The first four run at the hop and the last two run by
 // column as the first output row becomes due.
 std::size_t inverseColumnCount()const noexcept{return half_==4096?half_/16:0;}
 void beginInverse(const Complex* bins,Complex* packed)const noexcept{
  const auto columns=inverseColumnCount();
  if(columns==0){inverse(bins,packed);return;}
  packInverse(bins,packed);
  fft_.runFourStages<true>(packed,columns);
 }
 // Each column in [first, end) must be finished once, before reading it
 // from any output row. Smaller frame sizes use the complete inverse.
 void finishInverseColumns(Complex* packed,std::size_t first,std::size_t end)const noexcept{
  if(first<end&&end<=inverseColumnCount())fft_.finishInverseColumns(packed,first,end);
 }
};
}

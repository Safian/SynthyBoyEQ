#include <chrono>
#include <string>
#include <new>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <FFT/FFT.h>
using namespace synthyboy::dsp;
static std::size_t allocations=0;
void* operator new(std::size_t n){
 ++allocations;
 if(auto p=std::malloc(n?n:1))return p;
 throw std::bad_alloc();
}
void operator delete(void* p) noexcept {std::free(p);}
void operator delete(void* p,std::size_t) noexcept {std::free(p);}
int main(int argc,char** argv){
for(std::size_t n:{2u,8u,64u,256u}){FFT fft(n);std::vector<std::complex<double>> x(n),orig(n);for(std::size_t i=0;i<n;++i)x[i]=orig[i]={std::sin(i*.7),std::cos(i*.3)};CHECK(fft.transform(x.data(),n));for(std::size_t k=0;k<n;++k){std::complex<double> y{};for(std::size_t i=0;i<n;++i)y+=orig[i]*std::polar(1.,-6.2831853071795864769*k*i/n);CHECK(std::abs(y-x[k])<1e-9);}CHECK(fft.transform(x.data(),n,true));for(std::size_t i=0;i<n;++i)CHECK(std::abs(x[i]-orig[i])<1e-12);CHECK(!fft.transform(x.data(),n-1));}
for(std::size_t n=2;n<=65536;n*=2){
 FFT fft(n);
 std::vector<std::complex<double>> x(n);
 x[n/2]={.25,-.75};
 const auto before=allocations;
 CHECK(fft.transform(x.data(),n));
 for(std::size_t k=0;k<n;++k)
  CHECK(x[k]==(k%2?std::complex<double>(-.25,.75):std::complex<double>(.25,-.75)));
 CHECK(fft.transform(x.data(),n,true));
 for(std::size_t k=0;k<n;++k)CHECK(x[k]==(k==n/2?std::complex<double>(.25,-.75):std::complex<double>()));
 CHECK(!fft.transform(nullptr,n)&&allocations==before);
 for(std::size_t k=0;k<n;++k)x[k]={std::sin(.371*k),std::cos(.677*k)};
 auto expected=x;
 CHECK(fft.transform(x.data(),n));
 for(auto k:{std::size_t(0),n/3,n/2,n-1}){
  std::complex<double> ref{};
  for(std::size_t i=0;i<n;++i)ref+=expected[i]*std::polar(1.,-2*std::acos(-1.)*((i*k)%n)/n);
  CHECK(std::abs(x[k]-ref)<1e-10*n);
 }
 CHECK(fft.transform(x.data(),n,true));
 for(std::size_t k=0;k<n;++k)CHECK(std::abs(x[k]-expected[k])<1e-12);
 if(argc==2&&std::string(argv[1])=="--measure"&&(n==512||n==2048||n==8192)){
  std::cout<<n;
  for(int j=-16;j<128;++j){
   auto t=std::chrono::steady_clock::now();
   CHECK(fft.transform(x.data(),n)&&fft.transform(x.data(),n,true));
   auto elapsed=std::chrono::steady_clock::now()-t;
   if(j>=0)std::cout<<','<<std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
  }
  std::cout<<'\n';
 }
}
// Compare both packed directions with the full complex spectrum, including
// DC, Nyquist, and interleaved even/odd sample order after bin edits.
for(std::size_t n:{4u,16u,128u,8192u}){
 FFT reference(n);
 RealFFT real(n);
 std::vector<std::complex<double>> full(n),packed(n/2),bins(n/2+1),deferred(n/2);
 for(std::size_t i=0;i<n;++i)full[i]=.23+std::sin(.371*i)+(i%2?.17:-.17);
 for(std::size_t i=0;i<n/2;++i)packed[i]={full[2*i].real(),full[2*i+1].real()};
 const auto before=allocations;
 CHECK(reference.transform(full.data(),n));
 real.forward(packed.data(),bins.data());
 for(std::size_t k=0;k<=n/2;++k){
  CHECK(std::abs(full[k]-bins[k])<1e-10);
  const double scale=k%3?.37:1.;
  full[k]*=scale;bins[k]*=scale;
  if(k&&k<n/2)full[n-k]*=scale;
 }
 real.inverse(bins.data(),packed.data());
 real.beginInverse(bins.data(),deferred.data());
 constexpr std::size_t chunk=32;
 const auto columns=real.inverseColumnCount();
 for(std::size_t first=0;first<columns;first+=chunk){
  const auto end=std::min(first+chunk,columns);
  real.finishInverseColumns(deferred.data(),first,end);
  for(std::size_t row=0;row<n/2;row+=columns)
   for(std::size_t j=first;j<end;++j)CHECK(deferred[row+j]==packed[row+j]);
 }
 CHECK(deferred==packed);
 CHECK(reference.transform(full.data(),n,true));
 for(std::size_t i=0;i<n/2;++i){
  CHECK(std::abs(full[2*i].real()-packed[i].real())<1e-12);
  CHECK(std::abs(full[2*i+1].real()-packed[i].imag())<1e-12);
 }
 CHECK(allocations==before);
}
for(std::size_t n:{16u,64u,128u,1024u,8192u}){
 RealFFT ref(n);RealFFT32 f32(n);
 std::vector<std::complex<double>> pd(n/2),bd(n/2+1),id(n/2);
 std::vector<std::complex<float>> pf(n/2),bf(n/2+1),df(n/2),rf(n/2);
 for(std::size_t i=0;i<n/2;++i){pd[i]={(.3+std::sin(.371*2*i))*4./n,std::cos(.677*(2*i+1))*4./n};pf[i]=std::complex<float>(pd[i]);}
 auto packed=pd;
 ref.forward(pd.data(),bd.data());
 f32.forward(pf.data(),bf.data());
 float err=0;
 for(std::size_t k=0;k<=n/2;++k)err=std::max(err,static_cast<float>(std::abs(std::complex<double>(bf[k])-bd[k])));
 if(!(err<2e-5f))std::cerr<<"fwd "<<n<<" "<<err<<"\n";CHECK(err<2e-5f);
 // Staged forward: groups placed bit-reversed, as SpectralDynamics does.
 if(n>=32){
  std::vector<float> x(n);std::vector<std::complex<float>> staged(n/2+1);
  for(std::size_t i=0;i<n/2;++i){x[2*i]=static_cast<float>(packed[i].real());x[2*i+1]=static_cast<float>(packed[i].imag());}
  const auto quarter=n/4;
  auto pair=[&](std::size_t s){const auto o=s&(n-1);return std::complex<float>(x[o],x[o+1]);};
  for(std::size_t remaining=quarter-2;;remaining-=2){
   const auto newest=(n-remaining-2)/2,group=f32.packedIndexForReversed(newest);
   const auto s=2*newest-3*quarter;
   f32.prepareForwardGroup(staged.data()+(group&~std::size_t{3}),pair(s),pair(s+2*quarter),pair(s+quarter),pair(s+3*quarter));
   if(remaining<quarter/4)f32.prepareForwardNextGroup(staged.data()+(group&~std::size_t{15}));
   if(remaining==0)break;
  }
  f32.forwardPreparedInPlace(staged.data(),16);
  float serr=0;
  for(std::size_t k=0;k<=n/2;++k)serr=std::max(serr,static_cast<float>(std::abs(std::complex<double>(staged[k])-bd[k])));
  if(!(serr<2e-5f))std::cerr<<n<<" "<<serr<<"\n";CHECK(serr<2e-5f);
 }
 ref.inverse(bd.data(),id.data());
 f32.inverse(bf.data(),rf.data());
 f32.beginInverse(bf.data(),df.data());
 const auto columns=f32.inverseColumnCount();
 if(columns)f32.finishInverseColumns(df.data(),0,columns);
 {auto sp=df;f32.beginInverse(bf.data(),sp.data());if(columns)f32.finishInverseColumns(sp.data(),0,columns);float serr2=0;for(std::size_t i=0;i<n/2;++i)serr2=std::max(serr2,static_cast<float>(std::abs(std::complex<double>(sp[i])-id[i])));CHECK(serr2<2e-5f);}
 float ierr=0,derr=0;
 for(std::size_t i=0;i<n/2;++i){ierr=std::max(ierr,static_cast<float>(std::abs(std::complex<double>(rf[i])-id[i])));derr=std::max(derr,static_cast<float>(std::abs(std::complex<double>(df[i])-id[i])));}
 if(!(ierr<2e-5f&&derr<2e-5f))std::cerr<<"inv "<<n<<" "<<ierr<<" "<<derr<<"\n";CHECK(ierr<2e-5f&&derr<2e-5f);
}
return EXIT_SUCCESS;
}

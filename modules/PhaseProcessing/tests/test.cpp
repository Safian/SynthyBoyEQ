#include <chrono>
#include <limits>
#include <string>
#include <new>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <PhaseProcessing/PhaseProcessing.h>
using namespace synthyboy::dsp;
int main(int argc,char** argv){
LinearPhaseFIR f;std::vector<double> mag(129,1.);CHECK(f.configure(mag,63));CHECK(f.latency()==31);for(std::size_t i=0;i<100;++i)CHECK(std::abs(f.process(i==0?1.:0.)-(i==31?1.:0.))<1e-12);for(std::size_t k=0;k<mag.size();++k)mag[k]=k<32?1.:0.;CHECK(f.configure(mag,63));auto h=f.coefficients();for(std::size_t i=0;i<h.size();++i)CHECK(h[i]==h[h.size()-1-i]);double dc=0,nyq=0;for(std::size_t i=0;i<h.size();++i){dc+=h[i];nyq+=(i%2?-1:1)*h[i];}CHECK(std::abs(dc-1)<.01);CHECK(std::abs(nyq)<.01);CHECK(!f.configure(mag,64));
// Known minimum-phase polynomial: |1 + 0.5 z^-1| recovers its causal taps.
MinimumPhaseFIR minimum;std::vector<double> target(513);for(std::size_t k=0;k<target.size();++k)target[k]=std::abs(1.+.5*std::polar(1.,-3.14159265358979323846*k/(target.size()-1)));
CHECK(minimum.configure(target,64)&&minimum.latency()==0);
for(std::size_t i=0;i<80;++i){const double expected=i==0?1.:i==1?.5:0.;CHECK(std::abs(minimum.process(i==0?1.:0.)-expected)<1e-10);}
const auto old=minimum.coefficients();target[0]=-1;CHECK(!minimum.configure(target,64)&&minimum.coefficients()==old);
// Check the streaming output against direct convolution across ring wraps.
target[0]=1.5;
CHECK(f.configure(target,511)&&minimum.configure(target,512));
const auto matchesConvolution=[](auto& filter,bool extreme=false){
 const auto& coefficients=filter.coefficients();
 std::vector<double> input(coefficients.size()*3+1);
 filter.reset();
 for(std::size_t i=0;i<input.size();++i){
  const bool invalid=i==coefficients.size()+1;
  input[i]=invalid?0.:std::sin(.017*i)+.1*std::cos(.42*i);
  if(extreme&&i==coefficients.size()+13)input[i]=1e101;
  double expected=0.;
  for(std::size_t k=0;k<std::min(i+1,coefficients.size());++k)
   expected+=coefficients[k]*input[i-k];
  const auto error=std::abs(filter.process(invalid?std::numeric_limits<double>::infinity():input[i])-expected);
  if(!(error<=5e-5*std::max(1.,std::abs(expected))))return false;
 }
 return true;
};
CHECK(matchesConvolution(f)&&matchesConvolution(minimum));
// A discontinuous magnitude exercises distant tail partitions in both designs.
std::vector<double> wideTarget(2049);
for(std::size_t k=0;k<wideTarget.size();++k)wideTarget[k]=k<514||k>1101?.3:1.6;
CHECK(f.configure(wideTarget,2047)&&minimum.configure(wideTarget,2048));
CHECK(matchesConvolution(f)&&matchesConvolution(minimum,true));
// Reset partly through a block. The discarded spectrum and overlap must stay silent.
for(int i=0;i<13;++i)f.process(1.);
f.reset();
for(std::size_t i=0;i<3000;++i)CHECK(f.process(0.)==0.);
const double pi=std::acos(-1.);
for(std::size_t taps:{255u,511u,1023u,2047u}){
 std::vector<double> linear(2049),causal(2049);
 for(std::size_t k=0;k<linear.size();++k){
  double c=std::cos(pi*k/2048);
  linear[k]=1+.5*c;
  causal[k]=std::sqrt(1.25+c);
 }
 CHECK(f.configure(linear,taps)&&minimum.configure(causal,taps));
 CHECK(f.latency()==taps/2&&minimum.latency()==0);
 // Off-grid DTFT versus closed-form polynomial responses, including phase.
 for(int i=0;i<=257;++i){
  auto z=std::polar(1.,-pi*i/257);
  auto dtft=[&](const auto& coeff){
   std::complex<double> y{};
   for(auto it=coeff.rbegin();it!=coeff.rend();++it)y=y*z+*it;
   return y;
  };
  auto l=dtft(f.coefficients()),c=dtft(minimum.coefficients());
  CHECK(std::abs(c-(1.+.5*z))<1e-10);
  auto delay=std::polar(1.,-pi*i/257*(taps/2));
  CHECK(std::abs(l-delay*(1.+.5*z.real()))<8e-5);
  CHECK(std::abs(std::arg(l/delay))<1e-10);
 }
 if(argc==2&&std::string(argv[1])=="--measure"){
  double sink=0;
  std::cout<<taps;
  for(int j=-16;j<128;++j){
   auto t=std::chrono::steady_clock::now();
   for(int i=0;i<128;++i)sink+=f.process(linear[i]);
   auto elapsed=std::chrono::steady_clock::now()-t;
   if(j>=0)std::cout<<','<<std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
  }
  CHECK(sink>0);
  std::cout<<'\n';
 }
}
return EXIT_SUCCESS;
}

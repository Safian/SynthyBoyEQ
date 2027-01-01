#include <chrono>
#include <limits>
#include <string>
#include <cstdlib>
#include <iostream>
#include <cmath>
#include <random>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <PhaseProcessing/PhaseProcessing.h>
using namespace synthyboy::dsp;
namespace {
// Decaying noise: every partition of every length carries weight.
std::vector<float> noise(std::size_t taps,unsigned seed){
 std::mt19937 rng(seed);std::uniform_real_distribution<float> u(-1.f,1.f);std::vector<float> h(taps);double sum=0;
 for(std::size_t i=0;i<taps;++i){h[i]=u(rng)*static_cast<float>(std::exp(-3.*double(i)/double(taps)));sum+=std::abs(h[i]);}
 for(auto& x:h)x=static_cast<float>(x*8./sum);
 return h;
}
std::vector<double> direct(const std::vector<float>& h,const std::vector<float>& x){
 std::vector<double> y(x.size());
 for(std::size_t i=0;i<x.size();++i){double s=0;for(std::size_t k=0,end=std::min(i+1,h.size());k<end;++k)s+=double(h[k])*x[i-k];y[i]=s;}
 return y;
}
}
int main(){
LinearPhaseFIR f;std::vector<double> mag(129,1.);CHECK(f.configure(mag,63));CHECK(f.latency()==31);for(std::size_t i=0;i<100;++i)CHECK(std::abs(f.process(i==0?1.:0.)-(i==31?1.:0.))<1e-12);for(std::size_t k=0;k<mag.size();++k)mag[k]=k<32?1.:0.;CHECK(f.configure(mag,63));auto h=f.coefficients();for(std::size_t i=0;i<h.size();++i)CHECK(h[i]==h[h.size()-1-i]);double dc=0,nyq=0;for(std::size_t i=0;i<h.size();++i){dc+=h[i];nyq+=(i%2?-1:1)*h[i];}CHECK(std::abs(dc-1)<.01);CHECK(std::abs(nyq)<.01);CHECK(!f.configure(mag,64));
const auto old=f.coefficients();mag[0]=-1;CHECK(!f.configure(mag,63)&&f.coefficients()==old);
const double pi=std::acos(-1.);
// A long transform in small pieces equals the long transform, both ways, for signals that start before sample 0 too.
for(std::size_t n:{16u,4096u,65536u})for(std::size_t taps:{1u,7u,255u,4097u,16383u}){
 if(taps>=n)continue;
 std::mt19937 rng(static_cast<unsigned>(taps));std::uniform_real_distribution<double> u(-1.,1.);using H=std::complex<double>;
 std::vector<H> spectrum(n/2+1),packed(n/2);for(auto& x:spectrum)x={u(rng),u(rng)};spectrum.front()=1.;spectrum.back()=-1.;
 const RealFFT whole(n);whole.inverse(spectrum.data(),packed.data());
 const auto first=-static_cast<std::ptrdiff_t>(taps/3);std::vector<double> part(taps);
 SplitTransform(n,taps).inverse([&](std::size_t k){return spectrum[k];},first,taps,part.data());
 for(std::size_t i=0;i<taps;++i){const auto k=(n+i-taps/3)%n;CHECK(std::abs(part[i]-(k&1?packed[k/2].imag():packed[k/2].real()))<1e-14);}
 std::vector<float> h(taps);for(auto& x:h)x=static_cast<float>(u(rng));
 std::fill(packed.begin(),packed.end(),H{});for(std::size_t i=0;i<taps;++i)if(i&1)packed[i/2].imag(h[i]);else packed[i/2].real(h[i]);
 whole.forward(packed.data(),spectrum.data());
 std::vector<std::size_t> bins;for(std::size_t k=0;k<n/2;k+=1+k%97)bins.push_back(k);bins.push_back(n/2);
 std::vector<H> some(bins.size());SplitTransform(n,taps).forward(h.data(),taps,bins,some.data());
 for(std::size_t i=0;i<bins.size();++i)CHECK(std::abs(some[i]-spectrum[bins[i]])<1e-10);
}
// Off-grid DTFT versus a closed-form response, including phase, up to the longest length.
for(std::size_t taps:{255u,511u,1023u,2047u,4095u,8191u,16383u}){
 std::vector<double> linear(32769);
 for(std::size_t k=0;k<linear.size();++k)linear[k]=1+.5*std::cos(pi*double(k)/32768);
 CHECK(f.configure(linear,taps)&&f.latency()==taps/2);
 for(int i=0;i<=57;++i){
  const auto z=std::polar(1.,-pi*i/57);std::complex<double> y{};
  for(auto it=f.coefficients().rbegin();it!=f.coefficients().rend();++it)y=y*z+double(*it);
  const auto delay=std::polar(1.,-pi*i/57*double(taps/2));
  CHECK(std::abs(y-delay*(1.+.5*z.real()))<8e-5);
 }
}
// The stereo engine against direct convolution, for every partition layout and every routing.
std::mt19937 rng(7);std::uniform_real_distribution<float> u(-.5f,.5f);
for(std::size_t taps:{1u,64u,65u,255u,1023u,1024u,1025u,2047u,4095u,8191u,16383u}){
 std::array<FIRKernel,4> kernel;for(unsigned p=0;p<4;++p)CHECK(kernel[p].replace(noise(taps,p+1)));
 const std::size_t length=taps+3000;
 std::array<std::vector<float>,2> x;for(auto& c:x){c.resize(length);for(auto& v:c)v=u(rng);}
 std::vector<float> mid(length),side(length);for(std::size_t i=0;i<length;++i){mid[i]=.5f*(x[0][i]+x[1][i]);side[i]=.5f*(x[0][i]-x[1][i]);}
 PartitionedConvolver c;CHECK(c.prepare(taps));
 for(auto basis:{FIRBasis::LeftRight,FIRBasis::MidSide,FIRBasis::Matrix}){
  CHECK(c.set({basis,{&kernel[0],&kernel[1],basis==FIRBasis::Matrix?&kernel[2]:nullptr,basis==FIRBasis::Matrix?&kernel[3]:nullptr}}));
  std::array<std::vector<double>,2> want;
  if(basis==FIRBasis::LeftRight)want={direct(kernel[0].coefficients(),x[0]),direct(kernel[1].coefficients(),x[1])};
  else if(basis==FIRBasis::MidSide){
   const auto m=direct(kernel[0].coefficients(),mid),s=direct(kernel[1].coefficients(),side);want={m,s};
   for(std::size_t i=0;i<length;++i){want[0][i]=m[i]+s[i];want[1][i]=m[i]-s[i];}
  }else{
   want={direct(kernel[0].coefficients(),x[0]),direct(kernel[2].coefficients(),x[0])};
   const auto a=direct(kernel[1].coefficients(),x[1]),b=direct(kernel[3].coefficients(),x[1]);
   for(std::size_t i=0;i<length;++i){want[0][i]+=a[i];want[1][i]+=b[i];}
  }
  // A reset partway through a tail block leaves nothing behind.
  for(int i=0;i<1500;++i){double l=1,r=-1;c.process(l,r);}
  c.reset();
  double worst=0;
  for(std::size_t i=0;i<length;++i){double l=x[0][i],r=x[1][i];c.process(l,r);worst=std::max({worst,std::abs(l-want[0][i]),std::abs(r-want[1][i])});}
  if(!(worst<2e-5)){std::cerr<<"taps "<<taps<<" basis "<<int(basis)<<" error "<<worst<<'\n';return EXIT_FAILURE;}
  c.reset();for(std::size_t i=0;i<3000;++i){double l=0,r=0;c.process(l,r);CHECK(l==0&&r==0);}
 }
}
// Leaving time to another stage moves the work of the tail, not its output, also after a reset and during an exchange.
for(std::size_t taps:{1025u,4095u,16383u})for(std::size_t every:{512u,2048u}){
 FIRKernel ka,kb;CHECK(ka.replace(noise(taps,1))&&kb.replace(noise(taps,2)));
 PartitionedConvolver even,yielding;
 for(auto* c:{&even,&yielding}){CHECK(c->prepare(taps));if(c==&yielding)c->yieldEvery(every);CHECK(c->set({FIRBasis::MidSide,{&ka,&kb}}));}
 for(int run=0;run<2;++run){
  for(int i=0;i<9000+700*run;++i){
   if(i==5000)for(auto* c:{&even,&yielding})CHECK(c->exchange({FIRBasis::LeftRight,{&kb,&ka}},900));
   double l=u(rng),r=u(rng),x=l,y=r;even.process(l,r);yielding.process(x,y);CHECK(l==x&&r==y);
  }
  even.reset();yielding.reset();
 }
}
// Exchange while playing: both filters run on one history, so the output is the old filter, a ramp, then exactly the new one.
for(std::size_t taps:{255u,1023u,4095u,16383u})for(std::size_t offset:{0u,1u,447u,511u})for(std::size_t ramp:{221u,1700u}){
 std::vector<float> a(taps),b(taps);a[taps/2]=1.f;b[taps/2]=.25f;b[taps-1]=.25f;
 FIRKernel ka,kb;CHECK(ka.replace(a)&&kb.replace(b));
 PartitionedConvolver c;CHECK(c.prepare(taps)&&c.set({FIRBasis::LeftRight,{&ka,&ka}}));
 const std::size_t change=taps+1024+offset,length=change+1024+ramp+3*taps/2+600;
 const auto in=[&](std::size_t i){return .5*std::sin(2*pi*220*double(i)/44100);};
 const auto was=[&](std::size_t i){return i>=taps/2?in(i-taps/2):0.;};
 const auto becomes=[&](std::size_t i){return .25*(was(i)+(i>=taps-1?in(i-taps+1):0.));};
 std::size_t first=0,last=0;double previous=0,step=0;
 for(std::size_t i=0;i<length;++i){
  if(i==change)CHECK(c.exchange({FIRBasis::LeftRight,{&kb,&kb}},ramp));
  if(c.ramping()&&!first)first=i;
  double l=in(i),r=in(i);c.process(l,r);CHECK(l==r);
  if(first&&!c.exchanging()&&!last)last=i;
  if(!first)CHECK(std::abs(l-was(i))<2e-6);
  else if(last&&i>last)CHECK(std::abs(l-becomes(i))<2e-6);
  else {const double mix=fadeShape(double(i-first+1)/double(ramp));CHECK(std::abs(l-(was(i)+(becomes(i)-was(i))*mix))<2e-6);}
  if(i>change)step=std::max(step,std::abs(l-previous));
  previous=l;
 }
 CHECK(first&&last==first+ramp-1);
 CHECK(first-change<=(taps>1024?2*firTailBlock:firHeadTaps));
 CHECK(step<.5*2*pi*220/44100+1.875/double(ramp));
}
// Non-finite and absurd input counts as silence and leaves no trace.
CHECK(f.configure(std::vector<double>(1025,1.),2047));
for(int i=0;i<3000;++i){const double y=f.process(i==10?std::numeric_limits<double>::infinity():i==11?1e101:0.);CHECK(y==0);}
return EXIT_SUCCESS;
}

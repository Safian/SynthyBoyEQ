#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <HighShelfFilter/HighShelfFilter.h>
using namespace synthyboy::dsp;
int main(){
auto k=highShelf(48000,1000,.707,6);CHECK(k);CHECK(std::abs(std::abs(k->response(pi))-std::pow(10.,6./20))<1e-10); CHECK(!highShelf(48000,24000,1,6));CHECK(!highShelf(48000,1000,0,6));
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){auto v=highShelf(fs,f,q,6);CHECK(v); Biquad b;CHECK(b.configure(*v));for(int i=0;i<1000;++i)CHECK(std::isfinite(b.process(i==0?1:0)));}

 double maxError=0,overshoot=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{1000.,.45*fs,.49*fs,.499*fs})for(double q:{.1,.707,2.,20.})for(double gain:{-30.,-6.,0.,6.,30.}){
  auto h=highShelf(fs,f,q,gain); CHECK(h);
  const double a=std::pow(10.,gain/40);
  CHECK(std::abs(std::abs(h->response(0))-1)<1e-8);
  CHECK(std::abs(std::abs(h->response(pi))/(a*a)-1)<1e-8);
  for(int n=-128;n<=128;n++){
   const double x=std::exp2(n/32.),w=2*std::atan(x*std::tan(pi*f/fs));
   const double damping=std::sqrt(a)*x/q;
   const double expected=a*std::hypot(1-a*x*x,damping)/std::hypot(a-x*x,damping);
   const double got=std::abs(h->response(w));
   const double err=std::abs(got/expected-1);
   CHECK(err<1e-7); maxError=std::max(maxError,err);
   const double excess=20*std::log10(got)-std::max(0.,gain);
   if(q<.71) CHECK(excess<1e-6);
   overshoot=std::max(overshoot,excess);
  }
 }
 CHECK(overshoot>1.);
 std::cout<<"relative error "<<maxError<<" overshoot dB "<<overshoot<<'\n';
return EXIT_SUCCESS;
}

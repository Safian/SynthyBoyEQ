#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <BellFilter/BellFilter.h>
using namespace synthyboy::dsp;
int main(){
auto k=bell(48000,1000,.707,6);CHECK(k);CHECK(std::abs(std::abs(k->response(2*pi*1000/48000))-std::pow(10.,6./20))<1e-10); CHECK(!bell(48000,24000,1,6));CHECK(!bell(48000,1000,0,6));
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){auto v=bell(fs,f,q,6);CHECK(v); Biquad b;CHECK(b.configure(*v));for(int i=0;i<1000;++i)CHECK(std::isfinite(b.process(i==0?1:0)));}

 double peak=0,motion=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,1000.,.49*fs})for(double q:{.1,.707,2.,20.})for(double gain:{-30.,0.,30.}){
  auto h=bell(fs,f,q,gain); CHECK(h);
  CHECK(std::abs(std::abs(h->response(2*pi*f/fs))/std::pow(10.,gain/20)-1)<1e-6);
  for(double w:{0.,pi})CHECK(std::abs(std::abs(h->response(w))-1)<1e-6);
  // Keep the transposed states across modulation. Biquad::configure resets them.
  double u=0,v=0,s1=0,s2=0;
  Biquad kernel; CHECK(kernel.configure(*h));
  for(int n=0;n<2048;n++){
   const double t=std::max(0.,(n-1024.)/1024.),x=.125*std::sin(.1*n);
   const double hz=f*(1-.5*t),db=gain*(1-2*t);
   const auto c=bell(fs,hz,q,db).value();
   double y=c.b0*x+u; u=c.b1*x-c.a1*y+v; v=c.b2*x-c.a2*y;
   const double g=std::tan(pi*hz/fs),a=std::pow(10.,db/40),d=1/(q*a);
   const double band=(s1+g*(x-s2))/(1+g*(g+d)),low=s2+g*band;
   s1=2*band-s1;s2=2*low-s2;
   const double tpt=x+d*(a*a-1)*band;
   CHECK(std::isfinite(y)&&std::isfinite(tpt));
   if(n<1024){
    const double error=std::abs(kernel.process(x)-tpt);
    CHECK(error<1e-8);peak=std::max(peak,error);
   }else motion=std::max(motion,std::abs(y-tpt));
  }
 }
 CHECK(motion>1e-5 && motion<10.);
 std::cout<<"static error "<<peak<<" motion delta "<<motion<<'\n';
return EXIT_SUCCESS;
}

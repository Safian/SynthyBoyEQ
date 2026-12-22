#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <NotchFilter/NotchFilter.h>
using namespace synthyboy::dsp;
int main(){
auto k=notch(48000,1000,.707);CHECK(k);CHECK(std::abs(k->response(2*pi*1000/48000))<1e-10); CHECK(!notch(48000,24000,1));CHECK(!notch(48000,1000,0));
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){auto v=notch(fs,f,q);CHECK(v); Biquad b;CHECK(b.configure(*v));for(int i=0;i<1000;++i)CHECK(std::isfinite(b.process(i==0?1:0)));}

 double worstNull=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){
  const auto h=notch(fs,f,q); CHECK(h);
  const double residual=std::abs(h->response(2*pi*f/fs));
  CHECK(residual<1e-7); worstNull=std::max(worstNull,residual);
  // Solve |x - 1/x| = 1/Q for the two analog half-power points.
  const double upper=std::hypot(1.,.5/q)+.5/q;
  for(double x:{1/upper,upper}){
   double w=2*std::atan(x*std::tan(pi*f/fs));
   CHECK(std::abs(std::norm(h->response(w))-.5)<1e-7);
  }
 }
 // Repeated periodic input avoids phase drift from an unbounded oscillator.
 Biquad filter; CHECK(filter.configure(*notch(48000,1500,20)));
 double power=0,tail=0;
 for(int i=0;i<65536;i++){
  const double y=filter.process(i<32768?std::sin(2*pi*(i%32)/32):0);
  if(i>=16384&&i<32768)power+=y*y;
  if(i>=49152)tail=std::max(tail,std::abs(y));
 }
 CHECK(std::sqrt(power/16384)<1e-12 && tail<1e-30);
 std::cout<<"null "<<worstNull<<" rms "<<std::sqrt(power/16384)<<" tail "<<tail<<'\n';
return EXIT_SUCCESS;
}

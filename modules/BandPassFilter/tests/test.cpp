#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <BandPassFilter/BandPassFilter.h>
using namespace synthyboy::dsp;
int main(){
auto k=bandPass(48000,1000,.707);CHECK(k);CHECK(std::abs(std::abs(k->response(2*pi*1000/48000))-1)<1e-10); CHECK(!bandPass(48000,24000,1));CHECK(!bandPass(48000,1000,0));
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){auto v=bandPass(fs,f,q);CHECK(v); Biquad b;CHECK(b.configure(*v));for(int i=0;i<1000;++i)CHECK(std::isfinite(b.process(i==0?1:0)));}

 double peakError=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){
  const auto h=bandPass(fs,f,q); CHECK(h);
  // Analog constant-peak prototype evaluated at warped frequency ratios.
  for(double ratio:{.01,.1,.5,1.,2.,10.,100.}){
   const double w=2*std::atan(ratio*std::tan(pi*f/fs));
   const double expected=1/std::hypot(1.,q*(ratio-1/ratio));
   const double error=std::abs(std::abs(h->response(w))-expected);
   CHECK(error<1e-7);
   peakError=std::max(peakError,error);
  }
  CHECK(std::abs(h->response(0))<1e-12 && std::abs(h->response(pi))<1e-12);
 }
 std::cout<<"peak magnitude error "<<peakError<<'\n';
return EXIT_SUCCESS;
}

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <TiltShelfFilter/TiltShelfFilter.h>
using namespace synthyboy::dsp;
int main(){
auto c=tiltShelf(48000,1000,.707,12);CHECK(c);auto H=[&](double w){return (*c)[0].response(w)*(*c)[1].response(w);};CHECK(std::abs(std::abs(H(0))-std::pow(10.,-6./20))<1e-10);CHECK(std::abs(std::abs(H(pi))-std::pow(10.,6./20))<1e-10);CHECK(std::abs(std::abs(H(2*pi*1000/48000))-1)<1e-10);

 CHECK(!tiltShelf(48000,24000,1,6)&&!tiltShelf(48000,1000,0,6));
 double symmetry=0,shapeDifference=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,.49*fs})for(double q:{.1,.707,2.,20.})for(double gain:{-30.,-6.,0.,6.,30.}){
  auto h=tiltShelf(fs,f,q,gain); CHECK(h);
  auto composite=[&](double w){return std::abs((*h)[0].response(w)*(*h)[1].response(w));};
  const double a=std::pow(10.,gain/40);
  CHECK(std::abs(composite(0)*a-1)<1e-7 && std::abs(composite(pi)/a-1)<1e-7);
  CHECK(std::abs(composite(2*pi*f/fs)-1)<1e-6);
  // Dedicated reciprocal second-order prototype with the same pivot and endpoints.
  auto dedicated=[&](double x){return std::hypot(1-a*x*x,std::sqrt(a)*x/q)/std::hypot(a-x*x,std::sqrt(a)*x/q);};
  CHECK(std::abs(dedicated(0)*a-1)<1e-12 && dedicated(1)==1 && std::abs(dedicated(1e9)/a-1)<1e-12);
  auto warped=[&](double x){return composite(2*std::atan(x*std::tan(pi*f/fs)));};
  for(double x:{.1,.25,.5,.75,1.}){
   const double error=std::abs(warped(x)*warped(1/x)-1);
   CHECK(error<1e-6 && std::abs(dedicated(x)*dedicated(1/x)-1)<1e-12);
   symmetry=std::max(symmetry,error);
   shapeDifference=std::max(shapeDifference,std::abs(20*std::log10(warped(x)/dedicated(x))));
  }
 }
 CHECK(shapeDifference>1.);
 std::cout<<"symmetry "<<symmetry<<" dB difference "<<shapeDifference<<'\n';
return EXIT_SUCCESS;
}

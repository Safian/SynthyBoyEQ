#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <LowShelfFilter/LowShelfFilter.h>
using namespace synthyboy::dsp;
int main(){
auto k=lowShelf(48000,1000,.707,6);CHECK(k);CHECK(std::abs(std::abs(k->response(0))-std::pow(10.,6./20))<1e-10); CHECK(!lowShelf(48000,24000,1,6));CHECK(!lowShelf(48000,1000,0,6));
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){auto v=lowShelf(fs,f,q,6);CHECK(v); Biquad b;CHECK(b.configure(*v));for(int i=0;i<1000;++i)CHECK(std::isfinite(b.process(i==0?1:0)));}

 double maxError=0,overshoot=0,matchedOvershoot=0,matchedNyquist=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,.4*fs})for(double q:{.1,.707,2.,20.})for(double gain:{-30.,-6.,0.,6.,30.}){
  auto h=lowShelf(fs,f,q,gain); CHECK(h);
  const double a=std::pow(10.,gain/40);
  CHECK(std::abs(std::abs(h->response(0))/(a*a)-1)<1e-7);
  CHECK(std::abs(std::abs(h->response(pi))-1)<1e-8);
  // Alternative matched-z design maps each analog root through exp(sT), anchoring DC.
  using Complex=std::complex<double>;
  const auto discriminant=std::sqrt(Complex(a/(q*q)-4*a,0));
  const auto root=[&](double sign){return (-std::sqrt(a)/q+sign*discriminant)*pi*f/fs;};
  const auto z1=std::exp(root(1)),z2=std::exp(root(-1)),p1=std::exp(root(1)/a),p2=std::exp(root(-1)/a);
  auto ratio=[&](Complex z){return std::abs((z-z1)*(z-z2)/((z-p1)*(z-p2)));};
  const double norm=a*a/ratio(1.);
  CHECK(std::abs(norm*ratio(1.)/(a*a)-1)<1e-12);
  matchedNyquist=std::max(matchedNyquist,std::abs(20*std::log10(norm*ratio(-1.))));
  for(int n=-128;n<=128;n++){
   double x=std::exp2(n/32.),w=2*std::atan(x*std::tan(pi*f/fs)),v=std::sqrt(a)*x/q;
   double expected=a*std::hypot(a-x*x,v)/std::hypot(1-a*x*x,v);
   double got=std::abs(h->response(w)),err=std::abs(got/expected-1);
   CHECK(err<1e-6);maxError=std::max(maxError,err);
   const double alt=norm*ratio(std::polar(1.,w));
   CHECK(std::isfinite(alt)&&alt>0);
   overshoot=std::max(overshoot,20*std::log10(got)-std::max(0.,gain));
   matchedOvershoot=std::max(matchedOvershoot,20*std::log10(alt)-std::max(0.,gain));
  }
 }
 CHECK(matchedNyquist>1.);
 std::cout<<"relative error "<<maxError<<" overshoot dB "<<overshoot<<" matched "<<matchedOvershoot<<" Nyquist error "<<matchedNyquist<<'\n';
return EXIT_SUCCESS;
}

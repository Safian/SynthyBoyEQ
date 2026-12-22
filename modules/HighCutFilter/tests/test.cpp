#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <HighCutFilter/HighCutFilter.h>
using namespace synthyboy::dsp;
int main(){
auto k=highCut(48000,1000,.707);CHECK(k);CHECK(std::abs(k->response(pi))<1e-10 && std::abs(std::abs(k->response(0))-1)<1e-10); CHECK(!highCut(48000,24000,1));CHECK(!highCut(48000,1000,0));
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){auto v=highCut(fs,f,q);CHECK(v); Biquad b;CHECK(b.configure(*v));for(int i=0;i<1000;++i)CHECK(std::isfinite(b.process(i==0?1:0)));}

 double worst=0,worstDelay=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{.4*fs,.45*fs,.49*fs,.499*fs})for(int order=1;order<=16;order++){
  const double w0=2*pi*f/fs,delta=std::sin(w0)*1e-5;
  auto response=[&](double w){
   std::complex<double> h=1.;
   if(order%2)h*=firstOrderHighCut(fs,f).value().response(w);
   for(int i=0;i<order/2;i++)h*=highCut(fs,f,.5/std::cos((2*i+1+order%2)*pi/(2*order))).value().response(w);
   return h;
  };
  for(double r:{.5,1.,2.,4.}){
   const double expected=1/std::hypot(1.,std::pow(r,order));
   const double error=std::abs(std::abs(response(2*std::atan(r*std::tan(w0/2))))/expected-1);
   CHECK(error<1e-7); worst=std::max(worst,error);
  }
  // Sum phase derivatives over the normalized analog Butterworth pole circle.
  double reference=0;
  for(int j=0;j<order;j++){
   auto pole=std::polar(1.,pi*(.5+(j+.5)/order));
   reference+=std::real(1./(std::complex<double>(0,1)-pole))/std::sin(w0);
  }
  double delay=-std::arg(response(w0+delta)/response(w0-delta))/(2*delta);
  CHECK(std::abs(delay/reference-1)<2e-6);
  worstDelay=std::max(worstDelay,std::abs(delay/reference-1));
 }
 std::cout<<"relative magnitude error "<<worst<<" delay error "<<worstDelay<<'\n';
return EXIT_SUCCESS;
}

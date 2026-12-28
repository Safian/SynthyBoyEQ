#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <LowCutFilter/LowCutFilter.h>
using namespace synthyboy::dsp;
static double db(const BiquadCoefficients& c,double w){return 20*std::log10(std::max(1e-15,std::abs(c.response(w))));}
// Largest distance in dB from the analog magnitude `squared(ratio)` between 20 Hz and 20 kHz (at 44.1 kHz), where that is above `floor`.
template<class F> double distance(const BiquadCoefficients& c,double fs,double f,double floor,F squared,double top=0){
 double worst=0;if(top==0)top=fs*(20000./44100);
 for(int i=0;i<=300;++i){const double hz=20*std::pow(top/20,i/300.),want=10*std::log10(std::max(1e-30,squared(hz/f)));if(want>floor)worst=std::max(worst,std::abs(db(c,2*pi*hz/fs)-want));}
 return worst;
}
int main(){
 CHECK(!lowCut(48000,24000,1));CHECK(!lowCut(48000,1000,0));CHECK(!firstOrderLowCut(48000,24000));
 double worst=0,worstFirst=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,15.,100.,1000.,.1*fs,.3*fs,.49*fs,.499*fs}){
  for(double q:{.1,.5,.707,2.,20.}){
   const auto h=lowCut(fs,f,q);CHECK(h);Biquad b;CHECK(b.configure(*h));
   CHECK(std::abs(db(*h,2*pi*f/fs)-20*std::log10(q))<1e-5&&std::abs(h->response(0))<1e-8);
   if(f<.4*fs)worst=std::max(worst,distance(*h,fs,f,-40,[&](double x){const double r=1/x;return 1/((1-r*r)*(1-r*r)+r*r/(q*q));}));
  }
  const auto h=firstOrderLowCut(fs,f);CHECK(h&&std::abs(db(*h,2*pi*f/fs)+10*std::log10(2.))<1e-6&&std::abs(h->response(0))<1e-8);
  if(f<.4*fs)worstFirst=std::max(worstFirst,distance(*h,fs,f,-40,[&](double x){const double r=1/x;return 1/(1+r*r);}));
 }
 std::cout<<"distance dB "<<worst<<" one pole "<<worstFirst<<'\n';
 CHECK(worst<2.6&&worstFirst<0.6);
 // Far below Nyquist the filter is the analog one, so a wrong Q or gain shows.
 double low=0;for(double q:{.3,1.,8.})low=std::max(low,distance(*lowCut(48000,500,q),48000,500,-40,[&](double r){return r*r*r*r/((1-r*r)*(1-r*r)+r*r/(q*q));},2000));
 std::cout<<"500 Hz dB "<<low<<'\n';CHECK(low<.02);
return EXIT_SUCCESS;
}

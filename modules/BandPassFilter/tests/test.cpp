#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <BandPassFilter/BandPassFilter.h>
#include <Biquad/AnalogPrototype.h>
using namespace synthyboy::dsp;
static double db(const BiquadCoefficients& c,double w){return 20*std::log10(std::max(1e-15,std::abs(c.response(w))));}
// Largest distance in dB from the analog magnitude `squared(ratio)` between 20 Hz and 20 kHz (at 44.1 kHz), where that is above `floor`.
template<class F> double distance(const BiquadCoefficients& c,double fs,double f,double floor,F squared,double top=0){
 double worst=0;if(top==0)top=fs*(20000./44100);
 for(int i=0;i<=300;++i){const double hz=20*std::pow(top/20,i/300.),want=10*std::log10(std::max(1e-30,squared(hz/f)));if(want>floor)worst=std::max(worst,std::abs(db(c,2*pi*hz/fs)-want));}
 return worst;
}
int main(){
 CHECK(!bandPass(48000,24000,1));CHECK(!bandPass(48000,1000,0));
 double worst=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,.1*fs,.3*fs,.49*fs,.499*fs})for(double q:{.1,.707,2.,20.}){
  const auto h=bandPass(fs,f,q);CHECK(h);Biquad b;CHECK(b.configure(*h));
  CHECK(std::abs(db(*h,2*pi*f/fs))<1e-6&&std::abs(h->response(0))<1e-9);
  for(double side:{.99,1.005})if(f*side<.4995*fs)CHECK(db(*h,2*pi*f*side/fs)<1e-6);
  if(f<.4*fs)worst=std::max(worst,distance(*h,fs,f,-40,[&](double r){return analog::bandPass(r,q);}));
 }
 std::cout<<"distance dB "<<worst<<'\n';
 CHECK(worst<1.5);
 // Far below Nyquist the filter is the analog one, so a wrong Q or gain shows.
 double low=0;for(double q:{.3,1.,8.})low=std::max(low,distance(*bandPass(48000,500,q),48000,500,-40,[&](double r){return analog::bandPass(r,q);},2000));
 std::cout<<"500 Hz dB "<<low<<'\n';CHECK(low<.02);
return EXIT_SUCCESS;
}

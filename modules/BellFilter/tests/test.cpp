#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <BellFilter/BellFilter.h>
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
 CHECK(!bell(48000,24000,1,6));CHECK(!bell(48000,1000,0,6));
 double worst=0,peak=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,.1*fs,.3*fs,.49*fs,.499*fs})for(double q:{.1,.707,2.,20.})for(double gain:{-30.,-6.,0.,3.,30.}){
  const auto h=bell(fs,f,q,gain);CHECK(h);Biquad b;CHECK(b.configure(*h));
  CHECK(std::abs(db(*h,2*pi*f/fs)-gain)<1e-6&&std::abs(db(*h,0))<1e-6);
  // The centre is the peak, and a cut undoes the boost.
  for(double side:{.99,1.005})if(f*side<.4995*fs)CHECK(std::abs(db(*h,2*pi*f*side/fs))<=std::abs(gain)+1e-6);
  const auto back=bell(fs,f,q,-gain);CHECK(back);
  for(double x:{.001,.3,1.,2.,3.1})CHECK(std::abs(db(*h,x)+db(*back,x))<1e-6);
  if(f<.4*fs)worst=std::max(worst,distance(*h,fs,f,-200,[&](double r){return analog::bell(r,q,gain);}));
  peak=std::max(peak,std::abs(h->a2));
 }
 std::cout<<"distance dB "<<worst<<" largest a2 "<<peak<<'\n';
 CHECK(worst<1.5);
 // 0 dB is the limit of a small gain, coefficient by coefficient, and leaves the signal bit for bit.
 for(double g:{-1e-6,0.,1e-6}){const auto a=bell(48000,60,2,g),b=bell(48000,60,2,0);CHECK(a&&b&&std::abs(a->a1-b->a1)<1e-6&&std::abs(a->a2-b->a2)<1e-6&&std::abs(a->b1-b->b1)<1e-6);}
 {Biquad b;CHECK(b.configure(*bell(48000,60,2,0)));for(int i=0;i<1000;++i){const double x=std::sin(.3*i);CHECK(b.process(x)==x);}}
 // Far below Nyquist the filter is the analog one, so a wrong Q or gain shows.
 double low=0;for(double q:{.3,1.,8.})low=std::max(low,distance(*bell(48000,500,q,12),48000,500,-40,[&](double r){return analog::bell(r,q,12);},2000));
 std::cout<<"500 Hz dB "<<low<<'\n';CHECK(low<.02);
return EXIT_SUCCESS;
}

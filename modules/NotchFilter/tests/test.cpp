#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <NotchFilter/NotchFilter.h>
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
 CHECK(!notch(48000,24000,1));CHECK(!notch(48000,1000,0));
 double worst=0,null=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,.1*fs,.3*fs,.49*fs,.499*fs})for(double q:{.1,.5,.707,2.,20.}){
  const auto h=notch(fs,f,q);CHECK(h);Biquad b;CHECK(b.configure(*h));
  null=std::max(null,std::abs(h->response(2*pi*f/fs)));CHECK(std::abs(db(*h,0))<1e-6);
  if(f<.4*fs)worst=std::max(worst,distance(*h,fs,f,-20,[&](double r){return analog::notch(r,q);}));
 }
 std::cout<<"distance dB "<<worst<<" null "<<null<<'\n';
 CHECK(worst<1&&null<1e-7);
 // Up to the highest accepted centre there is always a design, near the analog one and without a jump.
 double edge=0,jump=0;
 for(double fs:{44100.,48000.,192000.})for(double q:{.1,.7,5.,5.04,8.,12.,20.})for(int i=0;i<=200;++i){
  const double f=(.48+.019*i/200)*fs;const auto h=notch(fs,f,q),next=notch(fs,std::min(f*1.0001,.499*fs),q);CHECK(h&&next);
  edge=std::max(edge,distance(*h,fs,f,-20,[&](double r){return analog::notch(r,q);}));
  for(double x:{.01,.3,1.,2.,2.5})jump=std::max(jump,std::abs(db(*h,x)-db(*next,x)));
 }
 std::cout<<"edge dB "<<edge<<" jump "<<jump<<'\n';CHECK(edge<1.2&&jump<.1);
 // Repeated periodic input avoids phase drift from an unbounded oscillator.
 Biquad filter; CHECK(filter.configure(*notch(48000,1500,20)));
 double power=0,tail=0;
 for(int i=0;i<65536;i++){
  const double y=filter.process(i<32768?std::sin(2*pi*(i%32)/32):0);
  if(i>=16384&&i<32768)power+=y*y;
  if(i>=49152)tail=std::max(tail,std::abs(y));
 }
 CHECK(std::sqrt(power/16384)<1e-12 && tail<1e-30);
 // Far below Nyquist the filter is the analog one, so a wrong Q or gain shows.
 double low=0;for(double q:{.3,1.,8.})low=std::max(low,distance(*notch(48000,500,q),48000,500,-20,[&](double r){return analog::notch(r,q);},2000));
 std::cout<<"500 Hz dB "<<low<<'\n';CHECK(low<.02);
return EXIT_SUCCESS;
}

#include <FractionalSlope/FractionalSlope.h>
#include <cstdlib>
#include <iostream>
#include <limits>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;
 const auto db=[](double x){return 20*std::log10(std::max(x,1e-15));};
 double low=0,high=0,shaped=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double fc:{10.,100.,1000.,10000.,.3*fs})for(unsigned slope=6;slope<=96;slope+=6)for(auto direction:{CutDirection::HighPass,CutDirection::LowPass}){
  const auto design=butterworthCut(fs,fc,slope,direction);CHECK(design);CHECK(design->count==(slope/6+1)/2);
  CHECK(std::abs(std::abs(design->response(2*pi*fc/fs))-std::sqrt(.5))<1e-6);
  const auto distance=[&](const auto& d,double q,double floor){double worst=0;const double top=fs*(20000./44100);
   for(int i=0;i<=200;++i){const double f=20*std::pow(top/20,i/200.),want=db(*cutMagnitudeTarget(fs,fc,f,slope,direction,false,q));if(want>floor)worst=std::max(worst,std::abs(db(std::abs(d->response(2*pi*f/fs)))-want));}
   return worst;};
  auto& worst=direction==CutDirection::HighPass?low:high;worst=std::max(worst,distance(design,butterworthQ,-40));
  // Q moves the level at the corner by q/0.707; one pole has no resonance.
  for(double q:{.3,2.,8.}){const auto d=butterworthCut(fs,fc,slope,direction,q);CHECK(d);
   const double corner=std::sqrt(.5)*(slope>6?q/butterworthQ:1);
   CHECK(std::abs(std::abs(d->response(2*pi*fc/fs))/corner-1)<1e-6&&std::abs(*cutMagnitudeTarget(fs,fc,fc,slope,direction,false,q)/corner-1)<1e-9);
   if(slope<=24)shaped=std::max(shaped,distance(d,q,-20));}
 }
 std::cout<<"distance dB low cut "<<low<<" high cut "<<high<<" with Q "<<shaped<<'\n';
 CHECK(low<.6&&high<9&&shaped<4);
 CHECK(!butterworthCut(48000,1000,12,CutDirection::LowPass,0)&&!cutMagnitudeTarget(48000,1000,1000,12,CutDirection::LowPass,false,0));
 CHECK(!butterworthCut(48000,1000,7,CutDirection::LowPass));CHECK(!butterworthCut(48000,24000,96,CutDirection::LowPass));CHECK(!butterworthCut(48000,1000,102,CutDirection::HighPass));
 for(double a:{-1.,-.5,0.,.5,1.}){auto d=powerLaw(48000,2,48000,1000,a);CHECK(d);CHECK(std::abs(std::abs(d->response(2*pi*1000/48000))-1)<.02);CHECK(std::abs(20*std::log10(std::abs(d->response(2*pi*2000/48000)))-a*20*std::log10(2.))<.2);}
 CHECK(!powerLaw(48000,100,50,100,1));CHECK(!powerLaw(48000,2,44100,1000,std::numeric_limits<double>::quiet_NaN()));
 // The target is the analog Butterworth magnitude, also at Nyquist.
 for(unsigned slope:{6u,12u,30u,96u})for(double f:{100.,1000.,3000.,6000.,24000.}){
  const double r=f/3000;CHECK(std::abs(*cutMagnitudeTarget(48000,3000,f,slope,CutDirection::LowPass)*std::sqrt(1+std::pow(r,slope/3.))-1)<1e-9);
  CHECK(std::abs(*cutMagnitudeTarget(48000,3000,f,slope,CutDirection::HighPass)*std::sqrt(1+std::pow(r,slope/-3.))-1)<1e-9);}
 CHECK(*cutMagnitudeTarget(48000,3000,0,12,CutDirection::LowPass)==1&&*cutMagnitudeTarget(48000,3000,0,12,CutDirection::HighPass)==0);
 for(auto dir:{CutDirection::HighPass,CutDirection::LowPass})for(double slope:{6.01,17.5,35.9,95.99}){
  CHECK(std::abs(*cutMagnitudeTarget(48000,3000,3000,slope,dir)-std::sqrt(.5))<1e-12);
  const double a=*cutMagnitudeTarget(48000,3000,1000,slope,dir),b=*cutMagnitudeTarget(48000,3000,6000,slope,dir);
  CHECK(dir==CutDirection::LowPass?a>b:a<b);
 }
 CHECK(std::abs(*cutMagnitudeTarget(48000,3000,6000,11.99999,CutDirection::LowPass)-*cutMagnitudeTarget(48000,3000,6000,12.00001,CutDirection::LowPass))<1e-5);
 CHECK(std::abs(*cutMagnitudeTarget(48000,3000,2900,6.00001,CutDirection::LowPass,false,8)-*cutMagnitudeTarget(48000,3000,2900,6,CutDirection::LowPass,false,8))<1e-4);
 CHECK(*cutMagnitudeTarget(48000,3000,2999,0,CutDirection::LowPass,true)==1);
 CHECK(*cutMagnitudeTarget(48000,3000,3000,0,CutDirection::LowPass,true)==.5);
 CHECK(*cutMagnitudeTarget(48000,3000,3001,0,CutDirection::LowPass,true)==0);
 CHECK(!cutMagnitudeTarget(48000,3000,25000,12,CutDirection::LowPass));
 CHECK(!cutMagnitudeTarget(48000,3000,1000,97,CutDirection::LowPass));
return EXIT_SUCCESS;}

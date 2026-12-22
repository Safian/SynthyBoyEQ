#include <FractionalSlope/FractionalSlope.h>
#include <cstdlib>
#include <iostream>
#include <limits>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;
 for(double fs:{44100.,48000.,96000.,192000.})for(double fc:{10.,100.,1000.,10000.})for(unsigned slope=6;slope<=96;slope+=6)for(auto direction:{CutDirection::HighPass,CutDirection::LowPass}){
  auto design=butterworthCut(fs,fc,slope,direction);CHECK(design);CHECK(design->count==(slope/6+1)/2);
  CHECK(std::abs(std::abs(design->response(2*pi*fc/fs))-std::sqrt(.5))<2e-8);
  const double c=std::tan(pi*fc/fs);
  for(int point=0;point<=64;++point){
   const double ratio=std::pow(10.,point/32.-1.),f=std::atan(c*ratio)*fs/pi;
   const double expected=1/std::sqrt(1+std::pow(direction==CutDirection::LowPass?ratio:1/ratio,2.*slope/6));
   const double measured=std::abs(design->response(2*pi*f/fs));CHECK(std::abs(measured-expected)<2e-7);
  }
  // Recover the 10% and 90% amplitude crossings of the prewarped prototype.
  double crossing[2];
  for(int i=0;i<2;++i){
   const double gain=i==0?.1:.9,order=2.*slope/6;
   const double ratio=std::pow(1/(gain*gain)-1,(direction==CutDirection::LowPass?1.:-1.)/order);
   crossing[i]=std::atan(c*ratio)*fs/pi;
   CHECK(std::abs(std::abs(design->response(2*pi*crossing[i]/fs))-gain)<2e-7);
  }
  CHECK(direction==CutDirection::LowPass?crossing[0]>crossing[1]:crossing[0]<crossing[1]);
 }
 CHECK(!butterworthCut(48000,1000,7,CutDirection::LowPass));CHECK(!butterworthCut(48000,24000,96,CutDirection::LowPass));CHECK(!butterworthCut(48000,1000,102,CutDirection::HighPass));
 for(double a:{-1.,-.5,0.,.5,1.}){auto d=powerLaw(48000,5,23000,1000,a);CHECK(d);CHECK(std::abs(std::abs(d->response(2*pi*1000/48000))-1)<1e-8);CHECK(std::abs(20*std::log10(std::abs(d->response(2*pi*2000/48000)))-a*20*std::log10(2.))<.2);}
 CHECK(!powerLaw(48000,100,50,100,1));CHECK(!powerLaw(48000,5,23000,1000,std::numeric_limits<double>::quiet_NaN()));// Analytic target agrees with the digital Butterworth at every tested integer order.
 for(unsigned slope:{6u,12u,30u,96u})for(auto dir:{CutDirection::HighPass,CutDirection::LowPass}){
  auto d=butterworthCut(48000,3000,slope,dir);CHECK(d);
  for(double f:{0.,100.,1000.,3000.,6000.,12000.,24000.}){auto m=cutMagnitudeTarget(48000,3000,f,slope,dir);CHECK(m&&std::abs(*m-std::abs(d->response(2*pi*f/48000)))<1e-8);}
 }
 for(auto dir:{CutDirection::HighPass,CutDirection::LowPass})for(double slope:{6.01,17.5,35.9,95.99}){
  CHECK(std::abs(*cutMagnitudeTarget(48000,3000,3000,slope,dir)-std::sqrt(.5))<1e-12);
  const double a=*cutMagnitudeTarget(48000,3000,1000,slope,dir),b=*cutMagnitudeTarget(48000,3000,6000,slope,dir);
  CHECK(dir==CutDirection::LowPass?a>b:a<b);
 }
 CHECK(std::abs(*cutMagnitudeTarget(48000,3000,6000,11.99999,CutDirection::LowPass)-*cutMagnitudeTarget(48000,3000,6000,12.00001,CutDirection::LowPass))<1e-5);
 CHECK(*cutMagnitudeTarget(48000,3000,2999,0,CutDirection::LowPass,true)==1);
 CHECK(*cutMagnitudeTarget(48000,3000,3000,0,CutDirection::LowPass,true)==.5);
 CHECK(*cutMagnitudeTarget(48000,3000,3001,0,CutDirection::LowPass,true)==0);
 CHECK(!cutMagnitudeTarget(48000,3000,25000,12,CutDirection::LowPass));
 CHECK(!cutMagnitudeTarget(48000,3000,1000,97,CutDirection::LowPass));
return EXIT_SUCCESS;}

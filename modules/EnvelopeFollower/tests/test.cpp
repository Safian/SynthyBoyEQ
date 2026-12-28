#include <cstdlib>
#include <iostream>
#include <cmath>
#include <utility>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <EnvelopeFollower/EnvelopeFollower.h>
#include <EnvelopeFollower/LevelReference.h>
using namespace synthyboy::dsp;
int main(){
EnvelopeFollower e;CHECK(e.configure(48000,10,20));double y=0;for(int i=0;i<480;++i)y=e.process(1);CHECK(std::abs(y-(1-std::exp(-1.)))<1e-12);for(int i=0;i<960;++i)y=e.process(0);CHECK(std::abs(y-(1-std::exp(-1.))*std::exp(-1.))<1e-12);CHECK(e.process(NAN)==0);CHECK(!e.configure(0,0,0));

// RMS: a mean square over its own window, so one window after a step it reads sqrt(1-1/e).
CHECK(e.configure(48000,0,0,DetectorMode::RMS));e.reset();for(int i=0;i<480;++i)y=e.process(-1);CHECK(std::abs(y-std::sqrt(1-std::exp(-1.)))<1e-12);
double input=1;CHECK(e.process(1e300,input)==0&&input==0);
// A full-scale sine reads -3 dB whatever the timing is.
for(double f:{100.,1000.,9000.})for(bool adaptive:{false,true})for(const auto& [attack,release]:{std::pair<double,double>{0,0},{1,500},{10,100},{500,1},{100,2000}}){
 CHECK(e.configure(48000,attack,release,DetectorMode::RMS,adaptive));e.reset();
 for(int i=0;i<48000*6;++i)y=e.process(std::sin(2*3.14159265358979323846*f*i/48000));
 CHECK(f<500||std::abs(20*std::log10(y)+3.01)<.2);
}
EnvelopeFollower manual,automatic;CHECK(manual.configure(48000,10,20));CHECK(automatic.configure(48000,10,20,DetectorMode::Peak,true));
const double m=manual.process(1),a=automatic.process(1);CHECK(a>m&&std::abs(a-(1-std::exp(-1000./(48000*10*envelope_parameters::autoAttackFactor))))<1e-12);
for(int i=0;i<20000;++i){manual.process(1);automatic.process(1);}for(int i=0;i<960;++i){manual.process(0);automatic.process(0);}CHECK(automatic.process(0)>1.5*manual.process(0));automatic.reset();CHECK(automatic.process(NAN)==0);
CHECK(automatic.configure(48000,0,0,DetectorMode::RMS,true));{double level=0;CHECK(automatic.process(.5,level)==level&&level>0&&level<.5);}
LevelReference tracker;auto alpha=exponentialMeanCoefficient(1000,1000);CHECK(alpha&&!tracker.update(-200,*alpha,-100));CHECK(tracker.update(-20,*alpha,-100)==-20);for(int i=0;i<1000;++i)tracker.update(0,*alpha,-100);auto value=tracker.update(-200,*alpha,-100);CHECK(value&&std::abs(*value+20/std::exp(1.))<1e-10);tracker.reset();CHECK(!tracker.update(-200,*alpha,-100));CHECK(!exponentialMeanCoefficient(0,1000));

 for(double fs:{44100.,48000.,96000.,192000.})
 for(bool adaptive:{false,true}){
  const auto mode=DetectorMode::Peak;
  EnvelopeFollower live,prepared;
  CHECK(live.configure(fs,10.,20.,mode,adaptive));
  // Closed-form response between gain steps. Fast attack until y reaches
  // half the detector input, then standard attack. The start of the release uses the Release time in both timings.
  const double fast=adaptive?2.5:10.;
  const int split=int(std::ceil(std::log(2.)*fast*fs/1000.));
  const int sustain=int(.025*fs);
  double last=0;
  auto amplitude=[](double state){return state;};
  for(int i=1;i<=sustain;++i){
   const double elapsed=std::min(i,split)/fast+std::max(0,i-split)/10.;
   last=live.process(-1.);
   CHECK(std::abs(last-amplitude(-std::expm1(-1000.*elapsed/fs)))<2e-12);
  }
  const double start=last;
  for(int i=1;i<=sustain;++i){
   last=live.process(0.);
   if(!adaptive||3*i<sustain)CHECK(std::abs(last-start*amplitude(std::exp(-1000.*i/(fs*20.))))<2e-12);
  }
  // Changing time constants keeps state. A held detector value cannot jump.
  CHECK(prepared.configure(fs,5000.,5000.,mode,!adaptive));
  live.applyPrepared(prepared);
  CHECK(std::abs(live.process(last)-last)<1e-12);
  CHECK(last<live.process(1.));
  CHECK(prepared.configure(fs,1.,2.,DetectorMode::RMS));
  live.applyPrepared(prepared);
  CHECK(mode==DetectorMode::Peak&&live.process(0.)==0);
 }
 // Automatic timing recovers with Release after a short hit and about four times slower after a sustained level.
 {
  const auto recovery=[](double hitMs,bool adaptive){
   EnvelopeFollower f;if(!f.configure(48000,1,100,DetectorMode::Peak,adaptive))return -1.;
   double y=0;for(int i=0;i<hitMs*48;++i)y=f.process(1);
   int n=0;for(const double end=.1*y;y>end&&n<480000;++n)y=f.process(0);
   return n/48.;
  };
  const double manual20=recovery(10,false);
  CHECK(std::abs(manual20-100*std::log(10.))<.1);
  CHECK(std::abs(recovery(10,true)-manual20)<.1*manual20);
  CHECK(recovery(3000,true)>3.8*manual20);
 }
 // The program reference waits for a settled detector, averages from there and ignores pauses.
 {
  const ProgramReferenceTiming t{*exponentialMeanCoefficient(1000,1000),-70,20,50,3000};
  ProgramReference reference;
  for(int i=0;i<50;++i)CHECK(!reference.update(-60+.8*i,t));
  CHECK(*reference.update(-20,t)==-20&&*reference.update(-10,t)==-15);
  for(int i=0;i<20000;++i)reference.update(-20,t);
  for(int i=0;i<2900;++i)CHECK(std::abs(*reference.update(i%2?-60:-200,t)+20)<1e-6);
  for(int i=0;i<13000;++i)reference.update(-60,t);
  CHECK(std::abs(*reference.update(-60,t)+60)<.1);   // a level that stays is the new program
 }
return EXIT_SUCCESS;
}

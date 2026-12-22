#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <EnvelopeFollower/EnvelopeFollower.h>
#include <EnvelopeFollower/LevelReference.h>
using namespace synthyboy::dsp;
int main(){
EnvelopeFollower e;CHECK(e.configure(48000,10,20));double y=0;for(int i=0;i<480;++i)y=e.process(1);CHECK(std::abs(y-(1-std::exp(-1.)))<1e-12);for(int i=0;i<960;++i)y=e.process(0);CHECK(std::abs(y-(1-std::exp(-1.))*std::exp(-1.))<1e-12);CHECK(e.process(NAN)==0);CHECK(!e.configure(0,0,0));

CHECK(e.configure(48000,10,20,DetectorMode::RMS));e.reset();for(int i=0;i<480;++i)y=e.process(1);CHECK(std::abs(y-std::sqrt(1-std::exp(-1.)))<1e-12);for(int i=0;i<960;++i)y=e.process(0);CHECK(std::abs(y-std::sqrt((1-std::exp(-1.))*std::exp(-1.)))<1e-12);
CHECK(e.configure(48000,0,0,DetectorMode::RMS));CHECK(e.process(-.5)==.5);CHECK(e.process(1e300)==0);
EnvelopeFollower manual,automatic;CHECK(manual.configure(48000,10,20));CHECK(automatic.configure(48000,10,20,DetectorMode::Peak,true));
const double m=manual.process(1),a=automatic.process(1);CHECK(a>m&&std::abs(a-(1-std::exp(-1000./(48000*10*envelope_parameters::autoAttackFactor))))<1e-12);
for(int i=0;i<20000;++i){manual.process(1);automatic.process(1);}CHECK(automatic.process(0)>manual.process(0));automatic.reset();CHECK(automatic.process(NAN)==0);
CHECK(automatic.configure(48000,0,0,DetectorMode::RMS,true));CHECK(automatic.process(.5)==.5&&automatic.process(0)==0);
LevelReference tracker;auto alpha=exponentialMeanCoefficient(1000,1000);CHECK(alpha&&!tracker.update(-200,*alpha,-100));CHECK(tracker.update(-20,*alpha,-100)==-20);for(int i=0;i<1000;++i)tracker.update(0,*alpha,-100);auto value=tracker.update(-200,*alpha,-100);CHECK(value&&std::abs(*value+20/std::exp(1.))<1e-10);tracker.reset();CHECK(!tracker.update(-200,*alpha,-100));CHECK(!exponentialMeanCoefficient(0,1000));

 for(double fs:{44100.,48000.,96000.,192000.})
 for(auto mode:{DetectorMode::Peak,DetectorMode::RMS})
 for(bool adaptive:{false,true}){
  EnvelopeFollower live,prepared;
  CHECK(live.configure(fs,10.,20.,mode,adaptive));
  // Closed-form response between gain steps. Fast attack until y reaches
  // half the detector input, then standard attack. Silence uses slow decay.
  const double fast=adaptive?2.5:10.;
  const int split=int(std::ceil(std::log(2.)*fast*fs/1000.));
  const int sustain=int(.025*fs);
  double last=0;
  auto amplitude=[mode](double state){return mode==DetectorMode::Peak?state:std::sqrt(state);};
  for(int i=1;i<=sustain;++i){
   const double elapsed=std::min(i,split)/fast+std::max(0,i-split)/10.;
   last=live.process(-1.);
   CHECK(std::abs(last-amplitude(-std::expm1(-1000.*elapsed/fs)))<2e-12);
  }
  const double start=last;
  for(int i=1;i<=sustain;++i){
   last=live.process(0.);
   CHECK(std::abs(last-start*amplitude(std::exp(-1000.*i/(fs*(adaptive?80.:20.)))))<2e-12);
  }
  // Changing time constants keeps state. A held detector value cannot jump.
  CHECK(prepared.configure(fs,5000.,5000.,mode,!adaptive));
  live.applyPrepared(prepared);
  CHECK(std::abs(live.process(last)-last)<1e-12);
  CHECK(last<live.process(1.));
  CHECK(prepared.configure(fs,1.,2.,mode==DetectorMode::Peak?DetectorMode::RMS:DetectorMode::Peak));
  live.applyPrepared(prepared);
  CHECK(live.process(0.)==0);
 }
return EXIT_SUCCESS;
}

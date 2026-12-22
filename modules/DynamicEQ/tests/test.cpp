#include <DynamicEQ/DynamicEQ.h>
#include <DynamicEQ/DynamicTransition.h>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;DynamicEQ d;DynamicConfig c;c.enabled=true;c.frequency=1000;c.q=1;c.rangeDb=-6;c.thresholdDb=-30;c.ratio=10;c.kneeDb=0;c.attackMs=0;c.releaseMs=100;c.trigger=TriggerMode::Free;
 CHECK(d.configure(48000,c));double max=0;for(int i=0;i<48000;++i){double l=.5*std::sin(2*pi*1000*i/48000),r=l;d.process(l,r,1,1);if(i>47000)max=std::max(max,std::abs(l));CHECK(l==r&&std::isfinite(l));}CHECK(std::abs(max-.5*std::pow(10.,-6./20))<1e-9);CHECK(std::abs(d.snapshot().appliedGainDb+6)<1e-10);
 c.rangeDb=6;c.placement=Placement::Left;CHECK(d.configure(48000,c));max=0;for(int i=0;i<48000;++i){double l=.1*std::sin(2*pi*1000*i/48000),r=l,dry=r;d.process(l,r,1,1);if(i>47000)max=std::max(max,std::abs(l));CHECK(r==dry);}CHECK(std::abs(max-.1*std::pow(10.,6./20))<1e-9);
 c.placement=Placement::Mid;c.source=DetectorSource::External;CHECK(d.configure(48000,c));double l=.2,r=.3;d.process(l,r,1,1);CHECK(l==.2&&r==.3&&d.snapshot().externalMissing);double ext=1;for(int i=0;i<48000;++i){l=.1*std::sin(2*pi*1000*i/48000);r=-l;double dry=l;d.process(l,r,0,0,&ext,&ext);CHECK(l==dry&&r==-dry);}CHECK(!d.snapshot().externalMissing);
 c.placement=Placement::Stereo;c.source=DetectorSource::Internal;c.type=FilterType::LowShelf;c.rangeDb=-6;CHECK(d.configure(48000,c));for(int i=0;i<48000;++i){l=r=.25;d.process(l,r,1,1);}CHECK(std::abs(l-.25*std::pow(10.,-6./20))<1e-10);
 c.type=FilterType::HighShelf;CHECK(d.configure(48000,c));for(int i=0;i<48000;++i){l=r=(i&1)?-.25:.25;d.process(l,r,1,1);}CHECK(std::abs(std::abs(l)-.25*std::pow(10.,-6./20))<1e-10);
 c.type=FilterType::Notch;CHECK(!d.configure(48000,c));c.type=FilterType::Bell;c.rangeDb=31;CHECK(!d.configure(48000,c));c.rangeDb=6;c.enabled=false;CHECK(d.configure(48000,c));l=.2;r=.3;d.process(l,r,1,1);CHECK(l==.2&&r==.3);// Auto threshold follows the sustained reference but responds to a sudden change.
c={};c.enabled=true;c.autoThreshold=true;c.trigger=TriggerMode::Free;c.attackMs=0;c.releaseMs=0;c.rangeDb=-12;c.kneeDb=0;c.ratio=10;CHECK(d.configure(48000,c));
for(int i=0;i<48000;++i){l=r=.2;d.process(l,r,.1,.1);}CHECK(std::abs(d.snapshot().effectiveThresholdDb-(-20+dynamic_parameters::autoMarginDb))<1e-9);CHECK(std::abs(d.snapshot().appliedGainDb)<1e-10);
for(int i=0;i<256;++i){l=r=.2;d.process(l,r,1,1);}CHECK(d.snapshot().appliedGainDb<-10);
for(int i=0;i<480000;++i){l=r=.2;d.process(l,r,1,1);}CHECK(std::abs(d.snapshot().effectiveThresholdDb-dynamic_parameters::autoMarginDb)<.01);CHECK(std::abs(d.snapshot().appliedGainDb)<1e-10);
d.reset();for(int i=0;i<256;++i){l=r=0;d.process(l,r,0,0);}CHECK(d.snapshot().appliedGainDb==0);
c={};c.enabled=true;c.trigger=TriggerMode::Free;c.autoTiming=true;c.rangeDb=-6;c.thresholdDb=-30;c.ratio=10;c.attackMs=10;c.releaseMs=100;CHECK(d.configure(48000,c));DynamicEQ manual;c.autoTiming=false;CHECK(manual.configure(48000,c));
for(int i=0;i<64;++i){double x=.2,y=.2,u=.2,v=.2;d.process(x,y,1,1);manual.process(u,v,1,1);}CHECK(d.snapshot().detectorDb>manual.snapshot().detectorDb);
DynamicTransition live;DynamicEQ prepared;c={};c.enabled=true;c.trigger=TriggerMode::Free;c.attackMs=0;c.releaseMs=0;c.thresholdDb=-30;c.ratio=10;c.rangeDb=-6;c.kneeDb=0;CHECK(prepared.configure(48000,c));live.applyPrepared(prepared,240);CHECK(live.enabled()&&live.transitioning());for(int i=0;i<4096;++i){l=r=.2*std::cos(2*pi*1000*i/48000);live.process(l,r,1,1);CHECK(std::isfinite(l)&&l==r);}CHECK(!live.transitioning()&&std::abs(live.snapshot().appliedGainDb+6)<1e-10);live.applyPrepared(prepared,240);CHECK(!live.transitioning()&&std::abs(live.snapshot().appliedGainDb+6)<1e-10);live.applyPrepared(DynamicEQ{},240);CHECK(live.enabled());for(int i=0;i<240;++i){l=.2;r=.3;live.process(l,r,1,1);}CHECK(!live.enabled()&&l==.2&&r==.3);

 // An isolated detector input must never leak to the dry path.
 for(auto trigger:{TriggerMode::Free,TriggerMode::BandLinked}){
  c={};c.enabled=true;c.frequency=1000;c.q=1;c.highPassHz=400;c.lowPassHz=4000;
  c.rangeDb=-12;c.attackMs=0;c.releaseMs=0;c.trigger=trigger;
  CHECK(d.configure(48000,c));
  double power=0;
  for(int i=0;i<9600;++i){
   const double input=std::sin(2*pi*400*i/48000);
   l=r=0;d.process(l,r,input,0);
   const auto tap=d.listenStereo();
   CHECK(l==0&&r==0&&tap[1]==0);
   if(i>=4800)power+=tap[0]*tap[0];
  }
  const auto warp=[](double f){return std::tan(pi*f/48000);};
  const double u=warp(400)/warp(1000);
  const double bell=trigger==TriggerMode::Free?1.:1./std::hypot(1.,u-1./u);
  const double expected=bell/std::sqrt(2*(1+std::pow(warp(400)/warp(4000),4)));
  CHECK(std::abs(std::sqrt(power/2400)-expected)<1e-10);
 }
 // Independent one-second reference step sampled every 16 frames.
 for(auto mode:{DynamicsMode::CompressAbove,DynamicsMode::ExpandBelow}){
  c={};c.enabled=true;c.trigger=TriggerMode::Free;c.autoThreshold=true;c.mode=mode;
  c.attackMs=c.releaseMs=0;c.rangeDb=-12;c.ratio=10;c.kneeDb=0;
  CHECK(d.configure(48000,c));
  const bool up=mode==DynamicsMode::CompressAbove;
  for(int i=0;i<16;++i){l=r=0;d.process(l,r,up?.1:1.,0);}
  for(int tick=1;tick<=32;++tick){
   for(int i=0;i<16;++i){l=r=0;d.process(l,r,up?1.:.1,0);}
   const double decay=std::exp(-tick/3000.);
   const double target=up?-20*decay+6:-20*(1-decay)-6;
   CHECK(std::abs(d.snapshot().effectiveThresholdDb-target)<1e-10);
   CHECK(std::abs(d.appliedGainDb()+12)<1e-10);
  }
 }
 // Validate every sample of both fades against separately running paths.
 c={};c.enabled=true;c.trigger=TriggerMode::Free;c.rangeDb=-9;c.thresholdDb=-20;
 DynamicEQ before,after;
 CHECK(before.configure(48000,c)&&live.configure(48000,c));
 c.autoTiming=true;c.autoThreshold=true;c.trigger=TriggerMode::BandLinked;c.highPassHz=500;
 CHECK(after.configure(48000,c)&&live.applyPrepared(after,127));
 CHECK(!live.applyPrepared(before,127));
 for(int i=1;i<=128;++i){
  const double input=(i%11==0)?1.:.125;
  double x=.25,y=-.5,u=x,v=y;l=x;r=y;
  before.process(x,y,input,-input);after.process(u,v,input,-input);
  live.process(l,r,input,-input);
  const double mix=std::min(1.,i/127.);
  CHECK(std::abs(l-((1-mix)*x+mix*u))<1e-13&&std::abs(r-((1-mix)*y+mix*v))<1e-13);
  for(int ch=0;ch<2;++ch)
   CHECK(std::abs(live.listenStereo()[ch]-((1-mix)*before.listenStereo()[ch]+mix*after.listenStereo()[ch]))<1e-13);
 }
 CHECK(!live.transitioning()&&live.applyPrepared(before,0));
 CHECK(live.listenStereo()==before.listenStereo());
return EXIT_SUCCESS;}

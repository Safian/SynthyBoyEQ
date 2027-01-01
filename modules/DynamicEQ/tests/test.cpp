#include <DynamicEQ/DynamicEQ.h>
#include <DynamicEQ/DynamicTransition.h>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <vector>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
using namespace synthyboy::dsp;
// Levels, law and gains run in single precision, in dB.
static constexpr double gainLimit=1e-5;
static_assert(dynamicType(FilterType::Bell)&&dynamicType(FilterType::LowShelf)&&dynamicType(FilterType::HighShelf)&&dynamicType(FilterType::TiltShelf));
static_assert(!dynamicType(FilterType::LowCut)&&!dynamicType(FilterType::HighCut)&&!dynamicType(FilterType::Notch)&&!dynamicType(FilterType::BandPass)&&!dynamicType(FilterType::AllPass)&&!dynamicType(FilterType::FlatTilt));
// Largest difference in dB between the transfer measured at a held gd and H(gs+gd)/H(gs), 20 Hz to 20 kHz. A constant
// external detector signal 12 dB over the threshold holds gd at -6 dB, between two nodes of the table. `whole`: the band in one
// piece against H(gs+gd).
static double heldError(FilterType type,double q,double gs,double f,double slope=0,bool whole=false){
 const double fs=44100,gd=-6;
 DynamicConfig c;c.enabled=true;c.type=type;c.frequency=f;c.q=q;c.slope=slope;c.staticGainDb=gs;c.rangeDb=-13;c.thresholdDb=-12;c.ratio=2;c.kneeDb=0;c.attackMs=c.releaseMs=0;c.trigger=TriggerMode::Free;c.source=DetectorSource::External;
 DynamicEQ d;if(!d.configure(fs,c))return 1e9;d.setWhole(whole);
 const double level=1;std::vector<double> h(1<<16);
 for(std::size_t i=0;i<64+h.size();++i){double l=i==64?1:0,r=l;d.process(l,r,0,0,&level,&level);if(i>=64)h[i-64]=l;}
 if(std::abs(d.appliedGainDb()-gd)>gainLimit)return 1e9;
 const auto target=*dynamicSections(fs,type,f,slope,q,gs+gd),base=*dynamicSections(fs,type,f,slope,q,gs);
 double worst=0;
 for(double hz=20;hz<=20000;hz*=1.07){
  const double w=2*pi*hz/fs;std::complex<double> sum{},phase{1};const auto step=std::polar(1.,-w);
  for(double x:h){sum+=x*phase;phase*=step;}
  worst=std::max(worst,std::abs(20*std::log10(std::abs(sum)*(whole?1.:std::abs(base.response(w)))/std::abs(target.response(w)))));
  worst=std::max(worst,std::abs(20*std::log10(std::abs(*DynamicEQ::frozenResponse(fs,c,hz,gd))*std::abs(base.response(w))/std::abs(target.response(w)))));
 }
 return worst;
}
int main(){DynamicEQ d;DynamicConfig c;c.enabled=true;c.frequency=1000;c.q=1;c.rangeDb=-6;c.thresholdDb=-30;c.ratio=10;c.kneeDb=0;c.attackMs=0;c.releaseMs=5000;c.trigger=TriggerMode::Free;
 CHECK(d.configure(48000,c));double max=0;for(int i=0;i<48000;++i){double l=.5*std::sin(2*pi*1000*i/48000),r=l;d.process(l,r,1,1);if(i>47000)max=std::max(max,std::abs(l));CHECK(l==r&&std::isfinite(l));}CHECK(std::abs(20*std::log10(max/.5)+6)<.001);CHECK(std::abs(d.snapshot().appliedGainDb+6)<.001);
 c.rangeDb=6;c.placement=Placement::Left;CHECK(d.configure(48000,c));max=0;for(int i=0;i<48000;++i){double l=.1*std::sin(2*pi*1000*i/48000),r=l,dry=r;d.process(l,r,1,1);if(i>47000)max=std::max(max,std::abs(l));CHECK(r==dry);}CHECK(std::abs(20*std::log10(max/.1)-6)<.001);
 c.placement=Placement::Mid;c.source=DetectorSource::External;CHECK(d.configure(48000,c));double l=.2,r=.3;d.process(l,r,1,1);CHECK(l==.2&&r==.3&&d.snapshot().externalMissing);double ext=1;for(int i=0;i<48000;++i){l=.1*std::sin(2*pi*1000*i/48000);r=-l;double dry=l;d.process(l,r,0,0,&ext,&ext);CHECK(l==dry&&r==-dry);}CHECK(!d.snapshot().externalMissing);
 c.placement=Placement::Stereo;c.source=DetectorSource::Internal;c.type=FilterType::LowShelf;c.rangeDb=-6;CHECK(d.configure(48000,c));for(int i=0;i<48000;++i){l=r=.25;d.process(l,r,1,1);}CHECK(std::abs(20*std::log10(l/.25)+6)<.001);
 c.type=FilterType::HighShelf;CHECK(d.configure(48000,c));for(int i=0;i<48000;++i){l=r=(i&1)?-.25:.25;d.process(l,r,1,1);}CHECK(std::abs(std::abs(l)-.25*std::abs(*DynamicEQ::frozenResponse(48000,c,24000,-6)))<1e-6&&std::abs(20*std::log10(std::abs(l)/.25)+6)<.1);
 c.type=FilterType::Notch;CHECK(!d.configure(48000,c));c.type=FilterType::Bell;c.rangeDb=31;CHECK(!d.configure(48000,c));c.rangeDb=6;c.enabled=false;CHECK(d.configure(48000,c));l=.2;r=.3;d.process(l,r,1,1);CHECK(l==.2&&r==.3);// Auto threshold follows the sustained reference but responds to a sudden change.
c={};c.enabled=true;c.autoThreshold=true;c.trigger=TriggerMode::Free;c.attackMs=0;c.releaseMs=0;c.rangeDb=-12;c.kneeDb=0;c.ratio=10;CHECK(d.configure(48000,c));
for(int i=0;i<48000;++i){l=r=.2;d.process(l,r,.1,.1);}CHECK(std::abs(d.snapshot().effectiveThresholdDb-(-20+dynamic_parameters::autoMarginDb))<gainLimit);CHECK(std::abs(d.snapshot().appliedGainDb)<1e-10);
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
  const double u=warp(400)/warp(1000);   // the band is a bilinear section, the detector low pass a matched one
  const double bell=trigger==TriggerMode::Free?1.:1./std::hypot(1.,u-1./u);
  const double expected=bell*std::abs(lowCut(48000,400,std::sqrt(.5))->response(2*pi*400/48000)*highCut(48000,4000,std::sqrt(.5))->response(2*pi*400/48000));
  CHECK(std::abs(std::sqrt(power/2400)-expected)<1e-10);
 }
 // Independent one-second reference step sampled every 16 frames.
 for(auto mode:{DynamicsMode::CompressAbove,DynamicsMode::ExpandBelow}){
  c={};c.enabled=true;c.trigger=TriggerMode::Free;c.autoThreshold=true;c.mode=mode;
  c.attackMs=c.releaseMs=0;c.rangeDb=-12;c.ratio=10;c.kneeDb=0;
  CHECK(d.configure(48000,c));
  const bool up=mode==DynamicsMode::CompressAbove;
  // Two seconds: the detector settles and the first cumulative mean has turned into the one-second one.
  for(int i=0;i<96000;++i){l=r=0;d.process(l,r,up?.1:1.,0);}
  for(int tick=1;tick<=32;++tick){
   for(int i=0;i<16;++i){l=r=0;d.process(l,r,up?1.:.1,0);}
   const double decay=std::exp(-tick/3000.);
   const double target=up?-20*decay+6:-20*(1-decay)-6;
   CHECK(std::abs(d.snapshot().effectiveThresholdDb-target)<gainLimit);
   CHECK(std::abs(d.appliedGainDb()+12)<gainLimit);
  }
 }
 // A steady tone gets no correction, neither when it starts after silence nor when it returns after a noisy pause.
 for(auto trigger:{TriggerMode::Free,TriggerMode::BandLinked})for(double f:{50.,130.,1000.}){
  c={};c.enabled=true;c.autoThreshold=true;c.trigger=trigger;c.frequency=f;c.rangeDb=-12;c.attackMs=10;c.releaseMs=100;
  CHECK(d.configure(48000,c));double lowest=0;
  for(int i=0;i<48000*8;++i){
   const bool tone=i>=48000&&(i<48000*4||i>=48000*6);
   const double input=(tone?.125:i>=48000?.0005:0.)*std::sin(2*pi*f*i/48000);l=r=input;d.process(l,r,input,input);
   lowest=std::min(lowest,d.appliedGainDb());
  }
  CHECK(lowest>-.05);
 }
 // Validate every sample of both fades against separately running paths.
 c={};c.enabled=true;c.trigger=TriggerMode::Free;c.rangeDb=-9;c.thresholdDb=-20;
 DynamicEQ before,after;
 CHECK(before.configure(48000,c)&&live.configure(48000,c));
 c.autoTiming=true;c.autoThreshold=true;c.trigger=TriggerMode::BandLinked;c.highPassHz=500;
 CHECK(after.configure(48000,c)&&live.applyPrepared(after,127));
 after.adoptState(before);
 CHECK(!live.applyPrepared(before,127));
 for(int i=1;i<=128;++i){
  const double input=(i%11==0)?1.:.125;
  double x=.25,y=-.5,u=x,v=y;l=x;r=y;
  before.process(x,y,input,-input);after.process(u,v,input,-input);
  live.process(l,r,input,-input);
  const double mix=fadeShape(std::min(1.,i/127.));
  CHECK(std::abs(l-((1-mix)*x+mix*u))<1e-13&&std::abs(r-((1-mix)*y+mix*v))<1e-13);
  for(int ch=0;ch<2;++ch)
   CHECK(std::abs(live.listenStereo()[ch]-((1-mix)*before.listenStereo()[ch]+mix*after.listenStereo()[ch]))<1e-13);
 }
 CHECK(!live.transitioning()&&live.applyPrepared(before,0));
 before.adoptState(after);
 CHECK(live.listenStereo()==before.listenStereo());
 // Continuous edits keep the detector: the gain reduction must not collapse towards zero.
 for(auto mode:{DetectorMode::Peak,DetectorMode::RMS})for(auto placement:{Placement::Stereo,Placement::Left}){
  c={};c.enabled=true;c.trigger=TriggerMode::Free;c.detector=mode;c.placement=placement;
  c.thresholdDb=-30;c.ratio=8;c.rangeDb=-30;c.attackMs=10;c.releaseMs=100;
  CHECK(live.configure(48000,c));
  double steady=0,edited=0;
  for(int i=0;i<96000;++i){
   if(i>=48000&&i%256==0){
    c.thresholdDb=-30-.01*((i/256)&1);CHECK(prepared.configure(48000,c)&&live.applyPrepared(prepared,240));
   }
   const double input=.5*std::sin(2*pi*1000*i/48000);l=r=input;live.process(l,r,input,input);
   if(i>=24000&&i<48000)steady+=l*l;
   if(i>=72000)edited+=l*l;
  }
  CHECK(std::abs(10*std::log10(edited/steady))<.1);
 }
 // The Range moves the gain of the band's own filter.
 for(double q:{.3,1.,10.})for(double gs:{0.,6.,-9.}){
  for(double f:{100.,1000.,10000.})CHECK(heldError(FilterType::Bell,q,gs,f)<.01);
  for(auto type:{FilterType::LowShelf,FilterType::HighShelf,FilterType::TiltShelf})CHECK(heldError(type,std::min(q,4.),gs,1000)<.05);
 }
 // The same behind the cascade of a steep band, and it takes the slope from that band.
 for(double slope:{24.,60.,96.})for(double gs:{0.,6.,-9.}){
  CHECK(heldError(FilterType::Bell,1,gs,1000,slope)<.01);
  for(auto type:{FilterType::LowShelf,FilterType::HighShelf,FilterType::TiltShelf})CHECK(heldError(type,.8,gs,1000,slope)<.05);
 }
 CHECK(heldError(FilterType::LowShelf,1,6,1000,6)<.05);
 // In one piece with its static filter the band keeps the same accuracy.
 for(double slope:{0.,6.,24.,96.})for(double gs:{0.,6.,-9.}){
  for(double f:{100.,1000.,10000.})if(slope!=6)CHECK(heldError(FilterType::Bell,1,gs,f,slope,true)<.01);
  for(auto type:{FilterType::LowShelf,FilterType::HighShelf,FilterType::TiltShelf})CHECK(heldError(type,.8,gs,1000,slope,true)<.05);
 }
 // It takes over from the static filter, and hands back to it, without a trace: the gain does not move here.
 for(auto placement:{Placement::Stereo,Placement::Right,Placement::Side})for(double link:{100.,0.})for(double slope:{0.,96.})for(auto type:{FilterType::Bell,FilterType::LowShelf}){
  BandConfig band;band.type=type;band.placement=placement;band.frequency=80;band.gain=9;band.cutSlope=slope;c=behindBand({},band,100);
  c.type=type;c.placement=placement;c.frequency=80;c.stereoLink=link;c.enabled=true;c.thresholdDb=0;c.kneeDb=0;c=behindBand(c,band,100);
  auto alone=std::make_unique<ParametricEQ>(),bank=std::make_unique<ParametricEQ>();CHECK(alone->prepare(48000)&&bank->prepare(48000)&&alone->configure(0,band)&&bank->configure(0,band)&&d.configure(48000,c));
  CHECK(bank->matches(0,c.type,c.placement,c.frequency,c.q,c.slope,c.staticGainDb));
  for(int k=0;k<90;++k){
   if(k==30){d.setWhole(true);d.resume(bank->history(0));}
   if(k==60)bank->resume(0,d.history());
   std::array<double,32> x{},y{},u{},v{};
   for(int i=0;i<32;++i){x[i]=u[i]=.2*std::sin(.011*(32*k+i));y[i]=v[i]=.1*std::sin(.017*(32*k+i)+1);}
   const auto keyL=x,keyR=y;
   for(int i=0;i<32;++i)alone->process(u[i],v[i]);
   if(k>=30&&k<60)d.process(x.data(),y.data(),keyL.data(),keyR.data(),nullptr,nullptr,32);else bank->processBand(0,x.data(),y.data(),32);
   for(int i=0;i<32;++i)CHECK(std::abs(x[i]-u[i])<1e-6&&std::abs(y[i]-v[i])<1e-6);
  }
 }
 // Without its sidechain the band in one piece is the static filter. Blocks of any length give the same samples.
 {
  c={};c.enabled=true;c.staticGainDb=6;c.source=DetectorSource::External;c.thresholdDb=-60;c.attackMs=0;CHECK(d.configure(48000,c));d.setWhole(true);
  double top=0;for(int i=0;i<48000;++i){l=r=.1*std::sin(2*pi*1000*i/48000);d.process(l,r,1,1);if(i>47000)top=std::max(top,std::abs(l));}
  CHECK(std::abs(20*std::log10(top/.1)-6)<.01&&d.snapshot().externalMissing);
  c.source=DetectorSource::Internal;
  for(double slope:{0.,24.,36.,48.,72.,96.})for(double link:{20.,100.})for(bool whole:{false,true}){
   c.slope=slope;c.stereoLink=link;DynamicEQ one,many;CHECK(one.configure(48000,c)&&many.configure(48000,c));one.setWhole(whole);many.setWhole(whole);
   std::vector<double> x(4096),y(4096),u,v;for(int i=0;i<4096;++i){x[i]=(i/700%2?.5:.01)*std::sin(.13*i);y[i]=.3*std::sin(.05*i);}
   u=x;v=y;const auto keyL=x,keyR=y;
   for(int i=0;i<4096;++i)one.process(x[i],y[i],keyL[i],keyR[i]);
   for(std::size_t i=0,m=1;i<4096;i+=m,m=m*7%199+1){m=std::min<std::size_t>(m,4096-i);many.process(&u[i],&v[i],&keyL[i],&keyR[i],nullptr,nullptr,m);}
   CHECK(x==u&&y==v);
  }
 }
 {
  BandConfig band;band.gain=6;band.cutSlope=45;c={};c.enabled=true;
  CHECK(behindBand(c,band,100).slope==48);band.type=FilterType::HighShelf;c.type=band.type;CHECK(behindBand(c,band,100).slope==48);
  c.type=FilterType::Bell;CHECK(behindBand(c,band,100).slope==0);
 }
 // Below the threshold nothing changes, to the last bit.
 for(double gs:{0.,8.})for(auto placement:{Placement::Stereo,Placement::Mid,Placement::Side}){
  c={};c.enabled=true;c.staticGainDb=gs;c.rangeDb=-12;c.thresholdDb=0;c.kneeDb=0;c.placement=placement;CHECK(d.configure(44100,c));
  for(int i=0;i<4410;++i){const double x=.5*std::sin(.1*i),y=.3*std::sin(.037*i);l=x;r=y;d.process(l,r,x,y);if(placement==Placement::Stereo)CHECK(l==x&&r==y);else CHECK(std::abs(l-x)<1e-15&&std::abs(r-y)<1e-15);}
 }
 // gd jumping between 0 and the whole Range at the fastest attack and release, behind the static filter: finite, within the
 // ringing any resonance has when its gain jumps (40 dB over the louder end at Q 10), and back on the held level afterwards.
 for(double f:{50.,5000.})for(double gs:{0.,30.,-30.})for(double range:{-30.,30.})for(auto type:{FilterType::Bell,FilterType::LowShelf,FilterType::HighShelf}){
  c={};c.enabled=true;c.type=type;c.frequency=f;c.q=10;c.staticGainDb=gs;c.rangeDb=range;c.thresholdDb=-40;c.ratio=100;c.kneeDb=0;c.attackMs=c.releaseMs=0;c.trigger=TriggerMode::Free;c.source=DetectorSource::External;CHECK(d.configure(44100,c));
  Biquad band;CHECK(band.configure(*dynamicBand(44100,type,f,10,gs)));
  const double w=2*pi*f/44100,quiet=std::abs(dynamicBand(44100,type,f,10,gs)->response(w)),held=std::max(quiet,std::abs(dynamicBand(44100,type,f,10,gs+range)->response(w)));
  double top=0,last=0;
  for(int i=0;i<88200;++i){const double key=i<44100&&i/337%2?1.:0.;l=r=band.process(.1*std::sin(w*i));d.process(l,r,0,0,&key,&key);CHECK(std::isfinite(l));top=std::max(top,std::abs(l));if(i>=83790)last=std::max(last,std::abs(l));}
  CHECK(20*std::log10(top/(.1*held))<40&&std::abs(20*std::log10(last/(.1*quiet)))<.1);
 }
 // The return does not take longer when the level was further over the threshold.
 {
  int samples[2]={};
  for(int k=0;k<2;++k){
   c={};c.enabled=true;c.trigger=TriggerMode::Free;c.thresholdDb=-30;c.ratio=10;c.kneeDb=0;c.rangeDb=-30;c.attackMs=0;c.releaseMs=100;CHECK(d.configure(48000,c));
   const double loud=k?std::pow(10.,-1./20):std::pow(10.,-24./20);
   for(int i=0;i<480;++i){l=r=0;d.process(l,r,loud,loud);}
   const double start=d.appliedGainDb();CHECK(start<-5);
   while(d.appliedGainDb()<.1*start&&samples[k]<96000){l=r=0;d.process(l,r,0,0);++samples[k];}
  }
  CHECK(std::abs(samples[0]-samples[1])<=16&&std::abs(samples[1]-4800*std::log(10.))<32);
 }
 // A type without a dynamic form is refused while enabled, not turned into a bell.
 for(auto type:{FilterType::LowCut,FilterType::HighCut,FilterType::Notch,FilterType::BandPass,FilterType::AllPass,FilterType::FlatTilt}){
  c={};c.type=type;CHECK(d.configure(48000,c));c.enabled=true;CHECK(!d.configure(48000,c));
 }
 // Peak to RMS and mono to stereo carry the level over in the right unit and to both detectors.
 c={};c.enabled=true;c.trigger=TriggerMode::Free;c.placement=Placement::Left;c.attackMs=0;c.releaseMs=5000;
 CHECK(before.configure(48000,c));l=r=0;before.process(l,r,.25,0);
 c.detector=DetectorMode::RMS;c.placement=Placement::Stereo;c.attackMs=5000;CHECK(after.configure(48000,c));after.adoptState(before);
 for(int i=0;i<32;++i){l=r=0;after.process(l,r,.25,.25);}
 CHECK(std::abs(after.snapshot().detectorDb-20*std::log10(.25))<.01);
 // Stereo link 0% processes L and R independently, while 100% links both channels to the louder detector.
 for(double link:{0.,100.}){
  c={};c.enabled=true;c.trigger=TriggerMode::Free;c.thresholdDb=-30;c.ratio=10;c.kneeDb=0;c.rangeDb=-12;c.attackMs=0;c.releaseMs=5000;c.stereoLink=link;
  CHECK(d.configure(48000,c));
  double rOut=0;
  for(int i=0;i<24000;++i){
   l=std::sin(2*pi*1000*i/48000);r=0.1*l;
   d.process(l,r,l,r);
   if(i>23000)rOut=std::max(rOut,std::abs(r));
  }
  const double db=20*std::log10(rOut/.1);
  if(link==0.)CHECK(db>-10.&&db<-8.);else CHECK(db<-11.);
 }
 // A change of the link alone is taken over, and neither channel lets go of its reduction. Linking again continues from the larger one.
 {
  c={};c.enabled=true;c.trigger=TriggerMode::Free;c.thresholdDb=-30;c.ratio=10;c.kneeDb=0;c.rangeDb=-12;c.attackMs=20;c.releaseMs=5000;
  CHECK(live.configure(48000,c));int n=0;
  const auto run=[&](int samples,double right){
   double worst=0;
   for(int i=0;i<samples;++i,++n){const double x=std::sin(2*pi*1000*n/48000);l=x;r=right*x;live.process(l,r,l,r);worst=std::max(worst,std::abs(r)/right);}
   return 20*std::log10(worst);
  };
  run(48000,1);c.stereoLink=99;CHECK(prepared.configure(48000,c)&&live.applyPrepared(prepared,240)&&live.transitioning());
  CHECK(run(4800,1)<-11);
  c.stereoLink=0;CHECK(prepared.configure(48000,c)&&live.applyPrepared(prepared,240));
  run(480000,.001);c.stereoLink=100;CHECK(prepared.configure(48000,c)&&live.applyPrepared(prepared,240));
  run(480,.001);CHECK(run(2400,.001)<-11);
 }
 // The law of the detector against the reference one, to 2e-5 dB of level; an expander multiplies that by its slope.
 for(auto mode:{DynamicsMode::CompressAbove,DynamicsMode::ExpandBelow})for(double threshold:{-120.,-33.,0.})for(double knee:{0.,6.,24.})for(double ratio:{1.,2.5,20.}){
  const GainLaw law(threshold,ratio,knee,30,mode);
  for(double db=-140;db<20;db+=.37){
   const float level=float(std::pow(10.,db/20));float out[4];law(Quad::of(level)).store(out);
   CHECK(std::abs(out[0]+*dynamicGainDb(20*std::log10(double(level)),threshold,ratio,knee,30,mode))<2*gainLimit*std::max(1.,ratio-1));
  }
 }
 // The table against the design, up to the largest Q and close to Nyquist, and the straight way between two reads: the damping k
 // stays over half of the smaller one at its ends.
 {
  unsigned seed=3;const auto u=[&]{seed=seed*1664525u+1013904223u;return seed/4294967296.;};
  const auto damping=[](const SvfSection& x){return double(x.e)/(2-double(x.e))/x.g-x.g;};
  for(auto type:{FilterType::Bell,FilterType::LowShelf,FilterType::HighShelf,FilterType::TiltShelf})for(double slope:{0.,24.,48.,96.})for(int k=0;k<60;++k){
   const double fs=44100,f=20*std::pow(1000.,u()),q=.1*std::pow(400.,u()),gs=k%4?60*u()-30:0,range=(u()<.5?-1:1)*(1+29*u());
   DynamicTable table;if(!table.design(fs,type,f,slope,q,gs,range))continue;
   for(int g=0;g<8;++g){
    const double amount=std::abs(range)*u(),gd=std::copysign(amount,range),to=std::copysign(std::clamp(amount+(2*u()-1)*table.straight(),0.,std::abs(range)),range);
    SvfSet a,b;table.read(gd,true,a);table.read(to,true,b);const auto n=table.sections(true);
    const auto target=*dynamicSections(fs,type,f,slope,q,gs+gd);
    for(double hz=20;hz<20000;hz*=1.6){
     const auto s=std::complex<double>(0,std::tan(pi*hz/fs));std::complex<double> h=a.gain;
     for(std::size_t i=0;i<n;++i){const auto& x=a.at[i];const double w=x.g,d=damping(x),v=x.q;const auto z=s/w;h*=(z*z+(2*double(x.p)-v*w+d)*z+(v+1))/(z*z+d*z+1.);}
     CHECK(std::abs(20*std::log10(std::abs(h)/std::abs(target.response(2*pi*hz/fs))))<.5);
    }
    for(std::size_t i=0;i<n;++i){
     auto m=a.at[i];const auto& y=b.at[i];const double least=std::min(damping(m),damping(y));m.g=.5f*(m.g+y.g);m.e=.5f*(m.e+y.e);
     CHECK(least>0&&damping(m)>.5*least);
    }
   }
  }
 }
return EXIT_SUCCESS;}

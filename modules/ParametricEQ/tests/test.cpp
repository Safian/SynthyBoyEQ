#include <cstdlib>
#include <iostream>
#include <cmath>
#include <memory>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <ParametricEQ/ParametricEQ.h>
#include <ParametricEQ/BandAudition.h>
using namespace synthyboy::dsp;
int main(){
ParametricEQ eq;CHECK(eq.prepare(48000));double l=.25,r=-.5;eq.process(l,r);CHECK(l==.25&&r==-.5);BandConfig b;b.gain=6;CHECK(eq.configure(23,b));CHECK(eq.occupied(23));CHECK(!eq.configure(24,b));CHECK(std::abs(std::abs(eq.response(1000).ll)-std::pow(10.,6./20))<1e-10);b.placement=Placement::Mid;CHECK(eq.configure(0,b));CHECK(eq.remove(23));CHECK(eq.occupied(0)&&!eq.occupied(23));auto h=eq.response(1000);CHECK(std::abs(h.ll-h.rr)<1e-12);CHECK(std::abs(h.lr-h.rl)<1e-12);CHECK(std::abs(h.ll-h.lr-1.)<1e-12);double power=0;for(int i=0;i<48000;++i){l=r=std::sin(2*pi*1000*i/48000);eq.process(l,r);if(i>=43200)power+=l*l;CHECK(std::abs(l-r)<1e-12);}CHECK(std::abs(std::sqrt(power/2400)-std::pow(10.,6./20))<1e-8);b.enabled=false;CHECK(eq.configure(0,b));l=.2;r=.3;eq.process(l,r);CHECK(l==.2&&r==.3);

CHECK(eq.prepare(48000));b={};b.type=FilterType::HighCut;b.frequency=1000;b.cutSlope=96;CHECK(eq.configure(0,b));CHECK(std::abs(std::abs(eq.response(1000).ll)-std::sqrt(.5))<1e-9);CHECK(std::abs(eq.response(2000).ll)<.00002);b.cutSlope=7;CHECK(!eq.configure(0,b));
b={};b.type=FilterType::FlatTilt;b.tiltSlope=3;CHECK(eq.configure(0,b));CHECK(std::abs(std::abs(eq.response(1000).ll)-1)<.02);CHECK(std::abs(20*std::log10(std::abs(eq.response(2000).ll))-3)<.2);
for(bool ms:{false,true}){CHECK(eq.prepare(48000));b={};b.gain=6;CHECK(eq.configure(0,b));auto before=eq.response(1200);CHECK(!eq.split(0,2,ms));CHECK(eq.split(0,1,ms));auto after=eq.response(1200);CHECK(std::abs(after.ll-before.ll)<1e-12&&std::abs(after.rr-before.rr)<1e-12&&std::abs(after.lr)<1e-12&&std::abs(after.rl)<1e-12);CHECK(!eq.split(0,1,ms));}
// Static gain scale is not master volume and raw settings survive redesign.
CHECK(eq.prepare(48000));b={};b.gain=12;CHECK(eq.configure(0,b));CHECK(eq.setGainScaleStopped(50));CHECK(eq.config(0)->gain==12);CHECK(std::abs(std::abs(eq.response(1000).ll)-std::pow(10.,.3))<1e-10);
CHECK(!eq.setGainScaleStopped(101)&&eq.gainScale()==50);CHECK(eq.setGainScaleStopped(0));CHECK(std::abs(eq.response(1000).ll-1.)<1e-10);b.type=FilterType::HighCut;b.cutSlope=6;CHECK(eq.configure(1,b));CHECK(std::abs(std::abs(eq.response(1000).ll)-std::sqrt(.5))<1e-9);
CHECK(eq.prepare(48000));b={};b.gain=6;ParametricEQ::PreparedBand stale;CHECK(ParametricEQ::prepareBand(48000,b,stale));CHECK(eq.setGainScaleStopped(50));CHECK(!eq.applyPrepared(0,stale));
ParametricEQ::PreparedBank bank;for(auto& x:bank)x=ParametricEQ::prepareRemoval(48000);CHECK(ParametricEQ::prepareBand(48000,b,bank[0],50));CHECK(ParametricEQ::prepareBand(48000,b,bank[1],50));CHECK(*eq.applyPreparedBank(bank)==2);CHECK(*eq.applyPreparedBank(bank)==0);bank[2]=stale;CHECK(!eq.applyPreparedBank(bank));CHECK(eq.occupied(0)&&eq.occupied(1)&&!eq.occupied(2));
CHECK(eq.prepare(48000));b={};b.type=FilterType::HighCut;b.frequency=4000;b.cutSlope=15.5;CHECK(!eq.configure(0,b));CHECK(eq.setLinearDesignOnlyStopped(true)&&eq.configure(0,b));CHECK(!eq.setLinearDesignOnlyStopped(false));l=.2;r=.3;CHECK(!eq.process(l,r)&&l==.2&&r==.3);CHECK(std::abs(std::abs(eq.response(4000).ll)-std::sqrt(.5))<1e-12);b.brickwall=true;CHECK(eq.configure(0,b));CHECK(std::abs(eq.response(3000).ll)==1&&std::abs(eq.response(5000).ll)==0);CHECK(eq.remove(0)&&eq.setLinearDesignOnlyStopped(false));
b={};b.type=FilterType::HighCut;b.frequency=12000;b.cutSlope=6;CHECK(eq.configure(0,b));CHECK(std::abs(*eq.targetMagnitude(0,24000)-1/std::sqrt(5.))<1e-12);
// The analog magnitude and the running sections agree for every type; Q shapes a cut above 6 dB/oct.
for(auto type:{FilterType::Bell,FilterType::LowShelf,FilterType::HighShelf,FilterType::LowCut,FilterType::HighCut,FilterType::Notch,FilterType::BandPass,FilterType::AllPass,FilterType::TiltShelf,FilterType::FlatTilt})for(double slope:{0.,24.}){
 b={};b.type=type;b.gain=9;b.q=.9;b.frequency=1500;b.tiltSlope=-2;b.cutSlope=slope;CHECK(eq.configure(0,b));
 for(double f:{40.,700.,1400.,3000.,9000.})if(*eq.targetMagnitude(0,f)>.05)CHECK(std::abs(20*std::log10(*eq.targetMagnitude(0,f)/std::abs(eq.response(f).ll)))<.35);
}
b={};b.type=FilterType::LowCut;b.frequency=100;b.q=2;b.cutSlope=6;CHECK(!usesQ(b));b.cutSlope=12;CHECK(usesQ(b)&&eq.configure(0,b)&&std::abs(std::abs(eq.response(100).ll)-2)<1e-9);b.brickwall=true;CHECK(!usesQ(b));
// Audition is the selected input contribution, independent of signed EQ gain.
BandAudition audition;b={};b.gain=-12;b.placement=Placement::Side;auto plan=prepareBandAudition(48000,b);CHECK(plan&&audition.apply(plan,0));
double solo=0;for(int i=0;i<4800;++i){double input=std::sin(2*pi*1000*i/48000);l=r=.7;audition.process(input,-input,l,r);CHECK(std::abs(l+r)<1e-12);if(i>=3360)solo+=l*l;}CHECK(std::abs(std::sqrt(solo/720)-1)<1e-9);
CHECK(audition.apply(std::nullopt,4)&&audition.transitioning());CHECK(!audition.apply(plan,4));for(int i=0;i<4;++i){l=.2;r=.3;audition.process(0,0,l,r);}CHECK(!audition.transitioning()&&!audition.active()&&l==.2&&r==.3);
for(auto type:{FilterType::AllPass,FilterType::TiltShelf,FilterType::FlatTilt}){b.type=type;auto broad=prepareBandAudition(48000,b);CHECK(broad&&audition.apply(broad,0));l=r=0;audition.process(.25,-.25,l,r);CHECK(l==.25&&r==-.25);}b.type=FilterType::Bell;b.enabled=false;CHECK(!prepareBandAudition(48000,b));
// A new cut order never starts from the history of another one: no burst above the louder of the two steady levels.
for(const auto slopes:{std::array<double,2>{6,12},{18,24},{30,36},{24,18},{0,6}})for(double f:{30.,100.}){
 CHECK(eq.prepare(48000));b={};b.type=FilterType::LowCut;b.frequency=f;b.cutSlope=slopes[0];b.q=.7071;CHECK(eq.configure(0,b));
 ParametricEQ::PreparedBand plan;b.cutSlope=slopes[1];CHECK(ParametricEQ::prepareBand(48000,b,plan));
 double peak=0;
 for(int i=0;i<96000;++i){
  if(i==48000)CHECK(eq.applyPrepared(0,plan,240));
  l=r=std::sin(2*pi*f*i/48000);CHECK(eq.process(l,r));if(i>=48000)peak=std::max(peak,std::abs(l));
 }
 CHECK(peak<1.05);
}
// Solo: the same plan again leaves the running filter alone, and a dragged band glides without a restart.
{
 BandAudition kept,repeated,dragged;b={};b.frequency=60;b.q=8;const auto solo=prepareBandAudition(48000,b);
 CHECK(solo&&kept.apply(solo,0)&&repeated.apply(solo,0)&&dragged.apply(solo,0));double lowest=1;
 for(int i=0;i<96000;++i){
  const double x=std::sin(2*pi*60*i/48000);
  if(i>=48000&&i%256==0){b.frequency=(i/256)%2?60.05:60;const auto moved=prepareBandAudition(48000,b);CHECK(repeated.apply(solo,240)&&!repeated.transitioning()&&moved&&dragged.apply(moved,240));}
  double kl=0,kr=0,rl=0,rr=0,dl=0,dr=0;kept.process(x,x,kl,kr);repeated.process(x,x,rl,rr);dragged.process(x,x,dl,dr);
  CHECK(rl==kl&&rr==kr);if(i>=48000&&i%800==200)lowest=std::min(lowest,std::abs(dl));
 }
 CHECK(lowest>.95);
}
// Compare each realized filter's impulse DFT against its control model across the band.
for(auto type:{FilterType::Bell,FilterType::LowShelf,FilterType::HighShelf,FilterType::LowCut,FilterType::HighCut,
               FilterType::Notch,FilterType::BandPass,FilterType::AllPass,FilterType::TiltShelf,FilterType::FlatTilt}){
 CHECK(eq.prepare(48000));
 b={};b.type=type;b.gain=6;b.q=1.5;b.frequency=1000;b.tiltSlope=3;
 CHECK(eq.configure(0,b));
 const std::array<double,5> frequencies{31.25,250.,1000.,4000.,17000.};
 std::array<std::complex<double>,frequencies.size()> actual{};
 for(int n=0;n<32768;++n){
  l=n==0?1.:0.;r=-.5*l;
  CHECK(eq.process(l,r)&&std::isfinite(l)&&std::abs(r+.5*l)<1e-12);
  for(std::size_t k=0;k<frequencies.size();++k)actual[k]+=l*std::polar(1.,-2*pi*frequencies[k]*n/48000.);
 }
 for(std::size_t k=0;k<frequencies.size();++k)CHECK(std::abs(actual[k]-eq.response(frequencies[k]).ll)<1e-9);
}
// Two separately prepared banks are the sample-by-sample oracle for the live crossfade of an incompatible edit.
{
 auto live=std::make_unique<ParametricEQ>();
 auto old=std::make_unique<ParametricEQ>();
 auto next=std::make_unique<ParametricEQ>();
 CHECK(live->prepare(48000)&&old->prepare(48000)&&next->prepare(48000));
 b={};b.frequency=700;b.gain=8;b.q=.7;
 CHECK(live->configure(0,b)&&old->configure(0,b));
 b.type=FilterType::HighCut;b.frequency=3100;b.cutSlope=24;
 CHECK(next->configure(0,b));
 CHECK(ParametricEQ::prepareBand(48000,b,bank[0]));
 for(std::size_t slot=1;slot<bank.size();++slot)bank[slot]=ParametricEQ::prepareRemoval(48000);
 constexpr int fade=23;
 for(int n=0;n<150;++n){
  if(n==48){const auto changed=live->applyPreparedBank(bank,fade);CHECK(changed&&*changed==1);}
  const double inL=std::sin(.39*n),inR=.3*std::cos(.83*n);
  double oldL=inL,oldR=inR,nextL=inL,nextR=inR;
  old->process(oldL,oldR);
  if(n>=48)next->process(nextL,nextR);
  const double mix=fadeShape(std::clamp(double(n-47)/fade,0.,1.));
  l=inL;r=inR;CHECK(live->process(l,r));
  CHECK(std::abs(l-(oldL+(nextL-oldL)*mix))<1e-12);
  CHECK(std::abs(r-(oldR+(nextR-oldR)*mix))<1e-12);
 }
}
// A compatible edit keeps the filter state: continuous tiny edits must not move the level of a resonant low band.
for(auto placement:{Placement::Stereo,Placement::Mid}){
 constexpr int every=256,fade=221,frames=44100*3;
 const double rate=44100,frequency=50;
 CHECK(eq.prepare(rate));
 b={};b.frequency=frequency;b.q=4;b.gain=12;b.placement=placement;
 CHECK(eq.configure(0,b));
 double steady=0,edited=0;
 for(int n=0;n<2*frames;++n){
  if(n>=frames&&n%every==0){
   b.gain=12-.01*((n/every)&1);ParametricEQ::PreparedBand plan;
   CHECK(ParametricEQ::prepareBand(rate,b,plan)&&eq.applyPrepared(0,plan,fade));
  }
  l=r=.05*std::sin(2*pi*frequency*n/rate);eq.process(l,r);
  if(n>=frames/2&&n<frames)steady+=l*l;
  if(n>=frames+frames/2)edited+=l*l;
 }
 CHECK(std::abs(10*std::log10(edited/steady))<.05);
}
// The glide ends exactly on the new coefficients, and a reset in the middle of it does too.
for(bool interrupted:{false,true}){
 auto moved=std::make_unique<ParametricEQ>(),fresh=std::make_unique<ParametricEQ>();
 CHECK(moved->prepare(48000)&&fresh->prepare(48000));
 b={};b.gain=6;CHECK(moved->configure(0,b));b.gain=-9;b.frequency=850;CHECK(fresh->configure(0,b));
 ParametricEQ::PreparedBand plan;CHECK(ParametricEQ::prepareBand(48000,b,plan)&&moved->applyPrepared(0,plan,64));
 for(int n=0;n<(interrupted?20:64);++n){l=r=0;moved->process(l,r);}
 if(interrupted)moved->reset();
 CHECK(!moved->transitioning(0));
 for(int n=0;n<500;++n){double x=std::sin(.1*n),y=x,u=x,v=x;moved->process(x,y);fresh->process(u,v);CHECK(x==u&&y==v);}
}
// A far jump must not reuse the history of the old filter: with it this edit overshoots by more than 40 dB.
{
 CHECK(eq.prepare(44100));b={};b.type=FilterType::LowCut;b.frequency=10863;b.q=17.6;CHECK(eq.configure(0,b));
 for(int n=0;n<20000;++n){l=r=std::sin(2*pi*7170*n/44100);eq.process(l,r);}
 b.frequency=17;b.q=.9;ParametricEQ::PreparedBand plan;CHECK(ParametricEQ::prepareBand(44100,b,plan)&&eq.applyPrepared(0,plan,221));
 double worst=0;for(int n=20000;n<40000;++n){l=r=std::sin(2*pi*7170*n/44100);eq.process(l,r);worst=std::max(worst,std::abs(l));}
 CHECK(worst<4);
}
// A flat tilt that turns over must not reuse its history either: gliding, this edit overshoots by more than 70 dB.
for(double sign:{-1.,1.}){
 CHECK(eq.prepare(48000));b={};b.type=FilterType::FlatTilt;b.frequency=20;b.tiltSlope=6*sign;CHECK(eq.configure(0,b));
 const auto in=[](int n){return std::sin(2*pi*20*n/48000);};
 for(int n=0;n<48000;++n){l=r=in(n);eq.process(l,r);}
 b.frequency=24;b.tiltSlope=-6*sign;ParametricEQ::PreparedBand plan;CHECK(ParametricEQ::prepareBand(48000,b,plan)&&eq.applyPrepared(0,plan,240));
 double worst=0;for(int n=48000;n<72000;++n){l=r=in(n);eq.process(l,r);worst=std::max(worst,std::abs(l));}
 std::cout<<"tilt turned over, peak "<<worst<<'\n';CHECK(worst<4);
}
// Rapid gain and Q automation keeps the Bell's center gain and the runtime finite.
for(double rate:{48000.,96000.,192000.}){
 CHECK(eq.prepare(rate));
 b={};b.frequency=1750;
 for(unsigned update=0;update<256;++update){
  b.gain=12.*std::sin(.13*update);b.q=.2+9.*(.5+.5*std::cos(.51*update));
  ParametricEQ::PreparedBand plan;
  CHECK(ParametricEQ::prepareBand(rate,b,plan)&&eq.applyPrepared(0,plan,8));
  CHECK(std::abs(std::abs(eq.response(b.frequency).ll)-std::pow(10.,b.gain/20))<1e-10);
  for(unsigned n=0;n<16;++n){
   l=.7*std::sin(.27*(16*update+n));r=-.5*l;
   CHECK(eq.process(l,r)&&std::isfinite(l)&&std::abs(r+.5*l)<1e-12);
  }
 }
}
// The complex analog prototype: its size is the target magnitude, and far below Nyquist it is what the matched sections do.
for(auto type:{FilterType::Bell,FilterType::LowShelf,FilterType::HighShelf,FilterType::LowCut,FilterType::HighCut,FilterType::Notch,FilterType::BandPass,FilterType::AllPass,FilterType::TiltShelf,FilterType::FlatTilt})
 for(double slope:{0.,6.,18.,48.})for(double q:{.3,.7071067811865476,4.}){
  if((type==FilterType::Bell||type==FilterType::BandPass)&&slope!=0&&std::fmod(slope,12.)!=0.)continue;
  BandConfig x;x.type=type;x.frequency=200;x.gain=-9;x.q=q;x.tiltSlope=2;x.cutSlope=slope;
  ParametricEQ::PreparedBand plan;CHECK(ParametricEQ::prepareBand(192000,x,plan));
  for(double f:{40.,170.,200.,260.,900.}){
   const auto analog=ParametricEQ::analogResponse(plan,f);
   if(type!=FilterType::AllPass)CHECK(std::abs(std::abs(analog)-ParametricEQ::analogMagnitude(plan,f))<1e-9*std::max(1.,std::abs(analog)));
   else CHECK(std::abs(std::abs(analog)-1)<1e-12);
   CHECK(std::abs(analog-ParametricEQ::preparedResponse(plan,f))<(type==FilterType::FlatTilt?.06:.03)*std::max(1.,std::abs(analog)));
  }
 }
// Steeper Bell, Shelves (LowShelf, HighShelf, TiltShelf) and BandPass (24, 48, 96 dB/oct): stability, center/passband gain, and boost/cut cancellation.
for(double slope:{24.,48.,96.})for(double f:{100.,1000.,10000.})for(double q:{.5,2.}){
 CHECK(eq.prepare(48000));
 BandConfig boost;boost.type=FilterType::Bell;boost.frequency=f;boost.q=q;boost.gain=12.;boost.cutSlope=slope;
 BandConfig cut=boost;cut.gain=-12.;
 CHECK(eq.configure(0,boost)&&eq.configure(1,cut));
 CHECK(std::abs(std::abs(eq.response(f).ll)-1.)<1e-9);
 CHECK(eq.remove(1)&&std::abs(std::abs(eq.response(f).ll)-std::pow(10.,12./20.))<1e-6);
 for(auto st:{FilterType::LowShelf,FilterType::HighShelf,FilterType::TiltShelf}){
  BandConfig sb;sb.type=st;sb.frequency=f;sb.q=q;sb.gain=9.;sb.cutSlope=slope;
  BandConfig sc=sb;sc.gain=-9.;
  CHECK(eq.configure(0,sb)&&eq.configure(1,sc));
  CHECK(std::abs(std::abs(eq.response(f).ll)-1.)<1e-9);
 }
 BandConfig bp;bp.type=FilterType::BandPass;bp.frequency=f;bp.q=q;bp.cutSlope=slope;
 CHECK(eq.configure(0,bp)&&eq.remove(1));
 CHECK(std::abs(std::abs(eq.response(f).ll)-1.)<1e-6&&std::abs(eq.response(20.).ll)<.2);
}
return EXIT_SUCCESS;
}

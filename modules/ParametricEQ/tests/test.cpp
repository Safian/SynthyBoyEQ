#include <cstdlib>
#include <iostream>
#include <cmath>
#include <memory>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <ParametricEQ/ParametricEQ.h>
#include <ParametricEQ/BandAudition.h>
using namespace synthyboy::dsp;
int main(){
ParametricEQ eq;CHECK(eq.prepare(48000));double l=.25,r=-.5;eq.process(l,r);CHECK(l==.25&&r==-.5);BandConfig b;b.gain=6;CHECK(eq.configure(23,b));CHECK(eq.occupied(23));CHECK(!eq.configure(24,b));CHECK(std::abs(std::abs(eq.response(1000).ll)-std::pow(10.,6./20))<1e-10);b.placement=Placement::Mid;CHECK(eq.configure(0,b));CHECK(eq.remove(23));CHECK(eq.occupied(0)&&!eq.occupied(23));auto h=eq.response(1000);CHECK(std::abs(h.ll-h.rr)<1e-12);CHECK(std::abs(h.lr-h.rl)<1e-12);CHECK(std::abs(h.ll-h.lr-1.)<1e-12);double amp=0;for(int i=0;i<48000;++i){l=r=std::sin(2*pi*1000*i/48000);eq.process(l,r);if(i>47000)amp=std::max(amp,std::abs(l));CHECK(std::abs(l-r)<1e-12);}CHECK(std::abs(amp-std::pow(10.,6./20))<1e-8);b.enabled=false;CHECK(eq.configure(0,b));l=.2;r=.3;eq.process(l,r);CHECK(l==.2&&r==.3);

CHECK(eq.prepare(48000));b={};b.type=FilterType::HighCut;b.frequency=1000;b.cutSlope=96;CHECK(eq.configure(0,b));CHECK(std::abs(std::abs(eq.response(1000).ll)-std::sqrt(.5))<1e-9);CHECK(std::abs(eq.response(2000).ll)<.00002);b.cutSlope=7;CHECK(!eq.configure(0,b));
b={};b.type=FilterType::FlatTilt;b.tiltSlope=3;CHECK(eq.configure(0,b));CHECK(std::abs(std::abs(eq.response(1000).ll)-1)<1e-8);CHECK(std::abs(20*std::log10(std::abs(eq.response(2000).ll))-3)<.2);
for(bool ms:{false,true}){CHECK(eq.prepare(48000));b={};b.gain=6;CHECK(eq.configure(0,b));auto before=eq.response(1200);CHECK(!eq.split(0,2,ms));CHECK(eq.split(0,1,ms));auto after=eq.response(1200);CHECK(std::abs(after.ll-before.ll)<1e-12&&std::abs(after.rr-before.rr)<1e-12&&std::abs(after.lr)<1e-12&&std::abs(after.rl)<1e-12);CHECK(!eq.split(0,1,ms));}
// Static gain scale is not master volume and raw settings survive redesign.
CHECK(eq.prepare(48000));b={};b.gain=12;CHECK(eq.configure(0,b));CHECK(eq.setGainScaleStopped(50));CHECK(eq.config(0)->gain==12);CHECK(std::abs(std::abs(eq.response(1000).ll)-std::pow(10.,.3))<1e-10);
CHECK(!eq.setGainScaleStopped(101)&&eq.gainScale()==50);CHECK(eq.setGainScaleStopped(0));CHECK(std::abs(eq.response(1000).ll-1.)<1e-10);b.type=FilterType::HighCut;b.cutSlope=6;CHECK(eq.configure(1,b));CHECK(std::abs(std::abs(eq.response(1000).ll)-std::sqrt(.5))<1e-9);
CHECK(eq.prepare(48000));b={};b.gain=6;ParametricEQ::PreparedBand stale;CHECK(ParametricEQ::prepareBand(48000,b,stale));CHECK(eq.setGainScaleStopped(50));CHECK(!eq.applyPrepared(0,stale));
ParametricEQ::PreparedBank bank;for(auto& x:bank)x=ParametricEQ::prepareRemoval(48000);CHECK(ParametricEQ::prepareBand(48000,b,bank[0],50));CHECK(ParametricEQ::prepareBand(48000,b,bank[1],50));CHECK(*eq.applyPreparedBank(bank)==2);CHECK(*eq.applyPreparedBank(bank)==0);bank[2]=stale;CHECK(!eq.applyPreparedBank(bank));CHECK(eq.occupied(0)&&eq.occupied(1)&&!eq.occupied(2));
CHECK(eq.prepare(48000));b={};b.type=FilterType::HighCut;b.frequency=4000;b.cutSlope=15.5;CHECK(!eq.configure(0,b));CHECK(eq.setLinearDesignOnlyStopped(true)&&eq.configure(0,b));CHECK(!eq.setLinearDesignOnlyStopped(false));l=.2;r=.3;CHECK(!eq.process(l,r)&&l==.2&&r==.3);CHECK(std::abs(std::abs(eq.response(4000).ll)-std::sqrt(.5))<1e-12);b.brickwall=true;CHECK(eq.configure(0,b));CHECK(std::abs(eq.response(3000).ll)==1&&std::abs(eq.response(5000).ll)==0);CHECK(eq.remove(0)&&eq.setLinearDesignOnlyStopped(false));
b={};b.type=FilterType::HighCut;b.frequency=12000;b.cutSlope=6;CHECK(eq.configure(0,b));CHECK(std::abs(eq.response(24000).ll)<1e-12);CHECK(std::abs(*eq.analogMagnitude(24000)-1/std::sqrt(5.))<1e-12);
// Audition is the selected input contribution, independent of signed EQ gain.
BandAudition audition;b={};b.gain=-12;b.placement=Placement::Side;auto plan=prepareBandAudition(48000,b);CHECK(plan&&audition.apply(plan,0));
for(int i=0;i<4800;++i){double input=std::sin(2*pi*1000*i/48000);l=r=.7;audition.process(input,-input,l,r);if(i>3000)CHECK(std::abs(l-input)<1e-10&&std::abs(r+input)<1e-10);}
CHECK(audition.apply(std::nullopt,4)&&audition.transitioning());CHECK(!audition.apply(plan,4));for(int i=0;i<4;++i){l=.2;r=.3;audition.process(0,0,l,r);}CHECK(!audition.transitioning()&&!audition.active()&&l==.2&&r==.3);
for(auto type:{FilterType::AllPass,FilterType::TiltShelf,FilterType::FlatTilt}){b.type=type;auto broad=prepareBandAudition(48000,b);CHECK(broad&&audition.apply(broad,0));l=r=0;audition.process(.25,-.25,l,r);CHECK(l==.25&&r==-.25);}b.type=FilterType::Bell;b.enabled=false;CHECK(!prepareBandAudition(48000,b));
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
// Two separately prepared banks are the sample-by-sample oracle for a live crossfade.
{
 auto live=std::make_unique<ParametricEQ>();
 auto old=std::make_unique<ParametricEQ>();
 auto next=std::make_unique<ParametricEQ>();
 CHECK(live->prepare(48000)&&old->prepare(48000)&&next->prepare(48000));
 b={};b.frequency=700;b.gain=8;b.q=.7;
 CHECK(live->configure(0,b)&&old->configure(0,b));
 b.frequency=3100;b.gain=-11;b.q=3;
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
  const double mix=std::clamp(double(n-47)/fade,0.,1.);
  l=inL;r=inR;CHECK(live->process(l,r));
  CHECK(std::abs(l-(oldL+(nextL-oldL)*mix))<1e-12);
  CHECK(std::abs(r-(oldR+(nextR-oldR)*mix))<1e-12);
 }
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
return EXIT_SUCCESS;
}

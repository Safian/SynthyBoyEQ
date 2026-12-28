// The note "Little effect" of the graph: when it shows, when it does not, and that it is never wrong for random settings.
#include <SDKAdapter/DisplayTelemetry.h>
#include <cstdlib>
#include <iostream>
#include <random>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
namespace {
using namespace synthyboy;
using Type=dsp::FilterType;using P=dsp::Placement;using EQ=dsp::ParametricEQ;
constexpr double fs=44100;
dsp::BandConfig band(Type type,double hz,double slope=0,double gain=0,P place=P::Stereo,double q=.71){
 dsp::BandConfig b;b.type=type;b.frequency=hz;b.cutSlope=slope;b.gain=gain;b.placement=place;b.q=q;b.enabled=true;return b;
}
dsp::DynamicConfig moving(const dsp::BandConfig& b,double rangeDb){
 dsp::DynamicConfig d;d.enabled=true;d.type=b.type;d.frequency=b.frequency;d.q=b.q;d.placement=b.placement;d.rangeDb=rangeDb;return d;
}
// What a listener gets: the matrix of all stages, the static ones in their order and then the dynamic gains, without the class under test.
// share: how far the dynamic gains have moved into their Range.
EQ::Response heard(const plugin::PluginConfig& c,double hz,double share){
 EQ::Response out;
 const bool linear=c.advanced.linearPhaseTaps!=0,phase=linear||c.advanced.naturalPhaseTaps!=0;
 for(const auto& b:c.bands)if(b&&b->enabled){
  EQ::PreparedBand plan;if(!EQ::prepareBand(fs,*b,plan,c.staticGainScale,linear))std::abort();
  out=EQ::cascadeResponse(out,phase?EQ::phaseModeResponse(plan,hz,linear):EQ::preparedResponse(plan,hz),b->placement);
 }
 for(std::size_t s=0;s<c.dynamics.size();++s)if(const auto& d=c.dynamics[s];d&&d->enabled&&dsp::dynamicType(d->type)){
  const auto shape=dsp::DynamicEQ::shape(fs,dsp::behindBand(*d,c.bands[s],c.staticGainScale),d->rangeDb*share);if(!shape)std::abort();
  out=EQ::cascadeResponse(out,shape->response(2*dsp::pi*hz/fs),d->placement);
 }
 return out;
}
// The largest change of a level when the band is taken out, as a share of the loudest level; less than 0.1 dB at a frequency does not
// count. Inputs: left, right, mid and side.
double changeWithout(const plugin::PluginConfig& c,std::size_t slot,double share){
 auto without=c;without.bands[slot]->enabled=false;
 double change=0,loudest=0;
 for(double hz=20;hz<20000;hz*=1.011){
  const auto a=heard(c,hz,share),b=heard(without,hz,share);
  double moved=0,here=0;
  const auto level=[&](std::complex<double> x,std::complex<double> y){moved=std::max(moved,std::abs(std::abs(x)-std::abs(y)));here=std::max(here,std::abs(x));};
  level(a.ll,b.ll);level(a.lr,b.lr);level(a.rl,b.rl);level(a.rr,b.rr);
  const double half=std::sqrt(.5);
  level((a.ll+a.lr)*half,(b.ll+b.lr)*half);level((a.rl+a.rr)*half,(b.rl+b.rr)*half);
  level((a.ll-a.lr)*half,(b.ll-b.lr)*half);level((a.rl-a.rr)*half,(b.rl-b.rr)*half);
  loudest=std::max(loudest,here);
  if(moved>.0115*here)change=std::max(change,moved);
 }
 return change/loudest;
}
}
int main(){
 auto shown=std::make_unique<mpc::DisplayTelemetry>();const auto cache=std::make_unique<mpc::CurveCache>();
 const auto by=[&](const plugin::PluginConfig& c,std::size_t slot,const mpc::GraphView* view=nullptr){
  if(!shown->sampleEQ(c,fs,nullptr,view,nullptr,cache.get()))std::abort();
  return shown->bands[slot].coveredBy;
 };
 const auto pair=[](dsp::BandConfig a,dsp::BandConfig b){plugin::PluginConfig c;c.bands[0]=a;c.bands[4]=b;return c;};
 // A low cut far below a steep one. The steep one stays without a note, whichever comes first.
 const auto low=band(Type::LowCut,30,18),high=band(Type::LowCut,100,48);
 CHECK(by(pair(low,high),0)==4&&by(pair(low,high),4)<0&&by(pair(high,low),4)==0&&by(pair(high,low),0)<0);
 CHECK(mpc::bandNote(shown->bands[4])=="Little effect: Band 1 cuts here"&&mpc::bandNote(shown->bands[0]).empty());
 // Nor does a turn of Q that moves the rest by a hundredth of a dB.
 CHECK(by(pair(band(Type::LowCut,30,18,0,P::Stereo,.7),band(Type::LowCut,100,48,0,P::Stereo,.7)),0)==4);
 // The zoom of the graph does not change the answer.
 mpc::GraphView zoomed;zoomed.zoom=4;zoomed.pan=1;CHECK(by(pair(low,high),0,&zoomed)==4);
 // Cuts that add up, two equal ones, and a pair that is too shallow: no note.
 CHECK(by(pair(band(Type::LowCut,80,48),high),0)<0&&by(pair(high,high),0)<0&&by(pair(high,high),4)<0);
 CHECK(by(pair(band(Type::LowCut,30,12),band(Type::LowCut,100,12)),0)<0);
 // A narrow bell far inside the range that is cut away, on every kind of channel. A wide one still lifts what is left by 0.1 dB.
 const auto bell=[](P place=P::Stereo){return band(Type::Bell,15000,0,6,place,10);};const auto cut=[](P place=P::Stereo){return band(Type::HighCut,100,48,0,place);};
 CHECK(by(pair(bell(),cut()),0)==4&&by(pair(band(Type::Bell,15000,0,6),band(Type::HighCut,2000,48)),0)<0);
 CHECK(by(pair(bell(P::Side),cut()),0)==4&&by(pair(bell(P::Side),cut(P::Side)),0)==4);
 CHECK(by(pair(bell(),cut(P::Side)),0)<0&&by(pair(bell(P::Left),cut(P::Right)),0)<0);
 // A band that is set to do nothing, is off, or belongs to a cut that is off: no note.
 auto off=pair(low,high);off.bands[4]->enabled=false;CHECK(by(off,0)<0);
 off=pair(low,high);off.bands[0]->enabled=false;CHECK(by(off,0)<0);
 CHECK(by(pair(band(Type::Bell,15000),cut()),0)<0&&by(pair(band(Type::AllPass,15000),cut()),0)<0);
 // A dynamic band has no note, and one that can lift the range again takes the note from the others.
 auto dynamic=pair(bell(),cut());dynamic.dynamics[0]=moving(*dynamic.bands[0],-6);CHECK(by(dynamic,0)<0);
 auto lifted=pair(band(Type::Bell,3000,0,6,P::Stereo,10),band(Type::HighCut,1000,42));CHECK(by(lifted,0)==4);
 lifted.bands[7]=band(Type::Bell,3000);lifted.dynamics[7]=moving(*lifted.bands[7],30);CHECK(by(lifted,0)<0);
 // Random settings of every type, channel, phase mode and dynamic range: no note may be wrong at any point of the dynamic gain.
 std::mt19937 random(7);const auto roll=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(random);};
 const auto pick=[&](unsigned n){return std::uniform_int_distribution<unsigned>(0,n-1)(random);};
 unsigned notes=0,onChannels=0,withDynamics=0;double worst=0;
 for(unsigned run=0;run<4000;++run){
  plugin::PluginConfig c;c.staticGainScale=pick(4)?100:roll(0,200);
  if(const auto mode=pick(3))(mode==1?c.advanced.linearPhaseTaps:c.advanced.naturalPhaseTaps)=1023;
  const bool channels=pick(2);bool dynamics=false;
  for(std::size_t s=0,n=2+pick(5);s<n;++s){
   auto b=band(s&&pick(3)?Type(pick(10)):pick(2)?Type::LowCut:Type::HighCut,20*std::pow(1000.,roll(0,1)),0,roll(-30,30),channels?P(pick(5)):P::Stereo,std::pow(10.,roll(-.7,1.3)));
   if(b.type==Type::LowCut||b.type==Type::HighCut)b.cutSlope=6*(1+pick(16));
   if(b.type==Type::FlatTilt)b.tiltSlope=roll(-6,6);
   c.bands[s*3]=b;
   if(dsp::dynamicType(b.type)&&!pick(3)){auto d=moving(b,roll(-30,30));if(!pick(4))d.placement=P(pick(5));c.dynamics[s*3]=d;dynamics=true;}
  }
  if(!shown->sampleEQ(c,fs,nullptr,nullptr,nullptr,cache.get()))continue;
  const auto bands=shown->bands;
  for(std::size_t s=0;s<bands.size();++s)if(bands[s].coveredBy>=0){
   ++notes;onChannels+=channels;withDynamics+=dynamics;
   for(const double share:{0.,.5,1.}){
    const double change=changeWithout(c,s,share);worst=std::max(worst,change);
    if(change>1.5e-3){std::cerr<<"wrong note: run "<<run<<" band "<<s+1<<" changes "<<20*std::log10(change)<<" dB\n";return EXIT_FAILURE;}
   }
  }
 }
 std::cout<<notes<<" notes, "<<onChannels<<" with channels, "<<withDynamics<<" with dynamics, largest change "<<20*std::log10(worst)<<" dB\n";
 CHECK(notes>200&&onChannels>40&&withDynamics>40);
 return EXIT_SUCCESS;
}

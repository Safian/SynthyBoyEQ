#include <SignalChain/SignalChain.h>
#include <iostream>
#include <cstdlib>
#include <vector>
#include <array>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
// Inside a helper that returns a value.
#define CHECK_AT(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(EXIT_FAILURE);}}while(false)
int main(){using namespace synthyboy;dsp::ParametricEQ eq;CHECK(eq.prepare(48000));plugin::SignalChain s;plugin::AdvancedConfig c;c.linearPhaseTaps=65;c.spectralFFT=128;c.spectral.rangeDb=0;CHECK(s.configure(48000,eq,c));CHECK(s.latency()==160&&s.phaseLatency()==32);for(std::size_t i=0;i<500;++i){double l=i==0?.25:0,r=i==0?-.5:0,dl=l,dr=r;s.staticEQ(eq,l,r);s.advanced(l,r);s.alignDry(dl,dr);CHECK(std::abs(l-dl)<2e-6&&std::abs(r-dr)<2e-6);}
 c.oversampling=4;c.character=dsp::CharacterMode::Subtle;CHECK(s.configure(48000,eq,c));CHECK(s.latency()==213);c.spectralFFT=127;CHECK(!s.configure(48000,eq,c)&&s.latency()==213);c.spectralFFT=0;dsp::BandConfig b;b.placement=dsp::Placement::Mid;CHECK(eq.configure(0,b));CHECK(s.configure(48000,eq,c)&&s.latency()==85);c.linearPhaseTaps=0;CHECK(s.configure(48000,eq,c)&&s.latency()==53);s.reset();double l=0,r=0;s.advanced(l,r);CHECK(l==0&&r==0);
 // Every routing in both phase modes: impulse DFT against the product of the band matrices. The linear design has the
 // digital magnitudes and no phase; the natural design has the analog prototype, magnitude and phase.
 using P=dsp::Placement;using Response=dsp::ParametricEQ::Response;
 const std::vector<std::vector<P>> routings{{P::Stereo,P::Stereo},{P::Left,P::Right},{P::Stereo,P::Left},{P::Mid,P::Side},{P::Side,P::Stereo},{P::Left,P::Mid},{P::Mid,P::Left,P::Side,P::Stereo}};
 constexpr std::size_t length=4096;
 for(bool linear:{true,false})for(const auto& routing:routings){
  CHECK(eq.prepare(48000));
  for(std::size_t i=0;i<routing.size();++i){dsp::BandConfig band;band.placement=routing[i];band.frequency=600.*double(i+1);band.gain=i%2?-7:9;band.q=.7;CHECK(eq.configure(i,band));}
  plugin::AdvancedConfig a;(linear?a.linearPhaseTaps:a.naturalPhaseTaps)=linear?2047:255;CHECK(s.configure(48000,eq,a));
  const double delay=double(s.phaseLatency());
  std::array<std::vector<double>,4> h;for(auto& x:h)x.resize(length);
  for(int side=0;side<2;++side){s.reset();for(std::size_t i=0;i<length;++i){double x=i==0&&side==0,y=i==0&&side==1;s.staticEQ(eq,x,y);h[side][i]=x;h[2+side][i]=y;}}
  for(double f:{200.,600.,1100.,1900.}){
   Response expected;
   for(std::size_t i=0;i<routing.size();++i){
    const auto band=*eq.config(i);dsp::ParametricEQ::PreparedBand prepared;CHECK(dsp::ParametricEQ::prepareBand(48000,band,prepared));
    const auto digital=dsp::ParametricEQ::preparedResponse(prepared,f);
    expected=dsp::ParametricEQ::cascadeResponse(expected,linear?std::complex<double>{std::abs(digital)}:dsp::ParametricEQ::analogResponse(prepared,f),routing[i]);
   }
   const std::array<std::complex<double>,4> want{expected.ll,expected.lr,expected.rl,expected.rr};
   for(std::size_t path=0;path<4;++path){
    std::complex<double> got{};for(std::size_t i=0;i<length;++i)got+=h[path][i]*std::polar(1.,-2*dsp::pi*f*(double(i)-delay)/48000);
    if(!(std::abs(got-want[path])<(linear?.01:.02))){std::cerr<<"linear "<<linear<<" routing "<<routing.size()<<" f "<<f<<" path "<<path<<" got "<<got<<" want "<<want[path]<<'\n';return EXIT_FAILURE;}
   }
  }
 }
 // A one-sided all-pass turns Mid into Side, so its position among bands of the other basis changes levels.
 for(bool linear:{true,false})for(int first:{0,1}){
  CHECK(eq.prepare(48000));dsp::BandConfig pass,bell;pass.type=dsp::FilterType::AllPass;pass.placement=P::Left;pass.frequency=2000;pass.q=.7;bell.placement=P::Mid;bell.frequency=2000;bell.gain=12;bell.q=.7;
  CHECK(eq.configure(std::size_t(first),pass)&&eq.configure(std::size_t(1-first),bell));
  plugin::AdvancedConfig a;(linear?a.linearPhaseTaps:a.naturalPhaseTaps)=linear?2047:255;CHECK(s.configure(48000,eq,a)&&s.latency()==(linear?1023u:64u));
  std::complex<double> left{},right{};for(std::size_t i=0;i<length;++i){double x=i==0,y=x;s.staticEQ(eq,x,y);const auto e=std::polar(1.,-2*dsp::pi*2000*(double(i)-double(s.phaseLatency()))/48000);left+=x*e;right+=y*e;}
  const double gain=first==0?1.:std::pow(10.,12/20.);
  CHECK(std::abs(std::abs(left)-gain)<.02*gain&&std::abs(std::abs(right)-gain)<.02*gain&&std::abs(left+right)<.02*gain);
 }
 // An all-pass band keeps its phase effect behind the FIR, and a full bank of stacked boosts stays designable.
 for(bool linear:{true,false}){
  plugin::AdvancedConfig a;(linear?a.linearPhaseTaps:a.naturalPhaseTaps)=255;
  CHECK(eq.prepare(48000));dsp::BandConfig band;band.type=dsp::FilterType::AllPass;CHECK(eq.configure(0,band)&&s.configure(48000,eq,a));
  std::complex<double> got{};for(std::size_t i=0;i<length;++i){double x=i==0,y=0;s.staticEQ(eq,x,y);CHECK(y==0);got+=x*std::polar(1.,-2*dsp::pi*700*(double(i)-double(s.phaseLatency()))/48000);}
  dsp::ParametricEQ::PreparedBand plan;CHECK(dsp::ParametricEQ::prepareBand(48000,band,plan));
  CHECK(std::abs(got-(linear?eq.response(700).ll:dsp::ParametricEQ::analogResponse(plan,700)))<2e-3);
  band={};band.gain=30;for(std::size_t i=0;i<dsp::ParametricEQ::capacity;++i)CHECK(eq.configure(i,band));
  CHECK(s.configure(48000,eq,a));
 }
 // Linear phase up to 16383 taps: a 30 Hz bell keeps its gain, and the response of the finished filter is what is heard.
 using Response=dsp::ParametricEQ::Response;
 const auto impulse=[&](plugin::SignalChain& chain,int side,std::size_t samples){
  std::array<std::vector<double>,2> h;h[0].resize(samples);h[1].resize(samples);chain.reset();
  for(std::size_t i=0;i<samples;++i){double x=i==0&&side==0,y=i==0&&side==1;chain.staticEQ(eq,x,y);h[0][i]=x;h[1][i]=y;}
  return h;
 };
 const auto at=[&](const std::vector<double>& h,double f,std::size_t latency){
  std::complex<double> sum{},e=std::polar(1.,2*dsp::pi*f*double(latency)/44100);const auto z=std::polar(1.,-2*dsp::pi*f/44100);
  for(double v:h){sum+=v*e;e*=z;}
  return sum;
 };
 CHECK(eq.prepare(44100));{dsp::BandConfig band;band.frequency=30;band.gain=12;band.q=1;CHECK(eq.configure(0,band));}
 for(std::size_t taps:{1023u,4095u,8191u,16383u}){
  plugin::AdvancedConfig a;a.linearPhaseTaps=taps;CHECK(s.configure(44100,eq,a)&&s.phaseLatency()==taps/2);
  const auto h=impulse(s,0,taps+64);
  const double got=20*std::log10(std::abs(at(h[0],30,taps/2)));
  CHECK(got>(taps==1023?6.:taps==4095?9.8:taps==8191?11.1:11.7)&&got<12.01);
  const std::array<double,4> f{20,30,100,1000};std::array<Response,4> graph;s.phaseBank()->response(f.data(),f.size(),graph.data());
  for(std::size_t i=0;i<f.size();++i)CHECK(std::abs(graph[i].ll-at(h[0],f[i],taps/2))<1e-3&&std::abs(graph[i].lr)<1e-9);
 }
 {plugin::AdvancedConfig a;a.linearPhaseTaps=16385;CHECK(!s.configure(44100,eq,a));a={};a.naturalPhaseTaps=257;CHECK(!s.configure(44100,eq,a));a.naturalPhaseTaps=31;CHECK(!s.configure(44100,eq,a));}
 // Natural Phase follows the analog prototype: exact in the bass, close up to the top, at a fixed delay.
 {
  const auto measure=[&](dsp::BandConfig band,std::size_t taps){
   CHECK_AT(eq.prepare(44100)&&eq.configure(0,band));
   plugin::AdvancedConfig a;a.naturalPhaseTaps=taps;CHECK_AT(s.configure(44100,eq,a)&&s.phaseLatency()==plugin::SignalChain::naturalDelay(taps)&&s.latency()==s.phaseLatency());
   return impulse(s,0,32768)[0];
  };
  for(std::size_t taps:{129u,255u}){
   dsp::BandConfig band;band.frequency=30;band.gain=12;band.q=1;
   auto h=measure(band,taps);CHECK(std::abs(20*std::log10(std::abs(at(h,30,64)))-12)<.05);
   band={};band.type=dsp::FilterType::LowCut;band.frequency=30;band.cutSlope=12;
   h=measure(band,taps);CHECK(std::abs(20*std::log10(std::abs(at(h,30,64)))+3.0103)<.05);
   band={};band.frequency=12000;band.gain=12;band.q=1;
   h=measure(band,taps);
   dsp::ParametricEQ::PreparedBand plan;CHECK(dsp::ParametricEQ::prepareBand(44100,band,plan));
   for(double f=20;f<=18000;f*=1.05){
    const auto want=dsp::ParametricEQ::analogResponse(plan,f),got=at(h,f,64);
    CHECK(std::abs(20*std::log10(std::abs(got)/std::abs(want)))<.2);
    if(f<=16000)CHECK(std::abs(std::arg(got/want))<5*dsp::pi/180);
   }
  }
 }
 // Natural Phase with every routing at once, and its graph.
 {
  CHECK(eq.prepare(44100));
  const std::array<P,4> place{P::Mid,P::Left,P::Side,P::Right};
  for(std::size_t i=0;i<4;++i){dsp::BandConfig band;band.placement=place[i];band.frequency=12000-2500.*double(i);band.gain=i%2?-9:9;band.q=1.5;if(i==2)band.type=dsp::FilterType::AllPass;CHECK(eq.configure(i,band));}
  plugin::AdvancedConfig a;a.naturalPhaseTaps=129;CHECK(s.configure(44100,eq,a));
  const std::array<double,5> f{50,1000,7000,9500,15000};std::array<Response,5> graph;s.phaseBank()->response(f.data(),f.size(),graph.data());
  const auto left=impulse(s,0,4096),right=impulse(s,1,4096);
  for(std::size_t i=0;i<f.size();++i){
   Response want;
   for(std::size_t k=0;k<4;++k){dsp::ParametricEQ::PreparedBand plan;CHECK(dsp::ParametricEQ::prepareBand(44100,*eq.config(k),plan));want=dsp::ParametricEQ::cascadeResponse(want,dsp::ParametricEQ::analogResponse(plan,f[i]),place[k]);}
   const std::array<std::complex<double>,4> got{at(left[0],f[i],64),at(right[0],f[i],64),at(left[1],f[i],64),at(right[1],f[i],64)},
    target{want.ll,want.lr,want.rl,want.rr},drawn{graph[i].ll,graph[i].lr,graph[i].rl,graph[i].rr};
   for(std::size_t path=0;path<4;++path)CHECK(std::abs(got[path]-target[path])<.03&&std::abs(got[path]-drawn[path])<1e-3);
  }
 }
 // Edits while playing: no click, and soon exactly the new filter. 16383 taps need no new history.
 for(const std::size_t taps:{16383u,129u})for(const P place:{P::Stereo,P::Mid}){
  const bool linear=taps>255;
  dsp::ParametricEQ before,after;CHECK(before.prepare(44100)&&after.prepare(44100));
  dsp::BandConfig band;band.frequency=220;band.gain=9;band.q=1;CHECK(before.configure(0,band));
  band.gain=-9;band.placement=place;CHECK(after.configure(0,band));
  dsp::BandConfig pass;pass.type=dsp::FilterType::AllPass;pass.frequency=400;CHECK(after.configure(1,pass));
  plugin::AdvancedConfig a;(linear?a.linearPhaseTaps:a.naturalPhaseTaps)=taps;
  plugin::SignalChain live,fresh;CHECK(live.configure(44100,before,a)&&fresh.configure(44100,after,a));
  const std::size_t change=taps+3000,done=change+2*dsp::firTailBlock+221,length=done+16000;
  double p1=0,p2=0,steady=0,edit=0;
  for(std::size_t i=0;i<length;++i){
   if(i==change){CHECK(live.submitPhase(live.preparePhase(44100,after)));CHECK(live.phaseBusy());CHECK(!live.submitPhase(live.preparePhase(44100,before)));}
   if(i==done)CHECK(!live.phaseBusy());
   const double x=.25*std::sin(2*dsp::pi*220*double(i)/44100);double l=x,r=-.5*x,nl=x,nr=-.5*x;
   live.staticEQ(before,l,r);fresh.staticEQ(before,nl,nr);
   const double curve=std::abs(l-2*p1+p2);p2=p1;p1=l;
   if(i>change-2000&&i<change)steady=std::max(steady,curve);
   if(i>=change)edit=std::max(edit,curve);
   // The sections of Natural Phase kept their state, so they approach the fresh ones as their own tails decay.
   if(i>=done+(linear?0:12000))CHECK(std::abs(l-nl)<2e-5&&std::abs(r-nr)<2e-5);
  }
  CHECK(edit<8*steady);   // the corners of a linear ramp; a switch would be two orders above
  // Back again, and a reset in the middle of the exchange takes the newest filter.
  CHECK(live.submitPhase(live.preparePhase(44100,before)));
  for(int i=0;i<700;++i){double l=.1,r=.1;live.staticEQ(before,l,r);}
  live.reset();CHECK(!live.phaseBusy()&&fresh.configure(44100,before,a));
  const auto x=impulse(live,0,taps+64),y=impulse(fresh,0,taps+64);
  for(std::size_t i=0;i<x[0].size();++i)CHECK(std::abs(x[0][i]-y[0][i])<1e-6);
 }
 // In blocks of any length the phase stage puts out what it does sample by sample, before, between and after changes of the
 // filter and the sections. Within a change the sections take turns at block boundaries, so there the two differ a little.
 for(std::size_t taps:{129u,1023u}){
  dsp::ParametricEQ before,after;CHECK(before.prepare(44100)&&after.prepare(44100));
  const P places[]={P::Stereo,P::Mid,P::Left,P::Side,P::Right};
  for(std::size_t i=0;i<10;++i){dsp::BandConfig b;b.type=i%4==3?dsp::FilterType::AllPass:dsp::FilterType::Bell;b.frequency=70*std::pow(1.7,double(i));b.gain=i%2?6:-6;b.cutSlope=48;b.placement=places[i%5];CHECK(before.configure(i,b));b.gain*=-.5;b.frequency*=1.1;if(i==7)b.type=dsp::FilterType::HighShelf;CHECK(after.configure(i,b));}
  plugin::AdvancedConfig a;(taps>255?a.linearPhaseTaps:a.naturalPhaseTaps)=taps;
  plugin::SignalChain single,blocks;CHECK(single.configure(44100,before,a)&&blocks.configure(44100,before,a));
  std::size_t at=0;std::array<double,40> l,r;
  for(std::size_t step=0;step<800;++step){
   const std::size_t n=1+step*7%40;
   if(step==200||step==500){const auto& to=step==200?after:before;CHECK(single.submitPhase(single.preparePhase(44100,to))&&blocks.submitPhase(blocks.preparePhase(44100,to)));}
   for(std::size_t i=0;i<n;++i){const double t=double(at+i)/44100;l[i]=.3*std::sin(2*dsp::pi*310*t)+.1*std::sin(2*dsp::pi*5200*t);r[i]=.3*std::cos(2*dsp::pi*470*t);}
   auto x=l,y=r;CHECK(blocks.staticEQ(before,l.data(),r.data(),n));
   for(std::size_t i=0;i<n;++i){CHECK(single.staticEQ(before,x[i],y[i]));const double limit=step<200||(step>=450&&step<500)||step>=750?1e-6:.05;CHECK(std::abs(x[i]-l[i])<limit&&std::abs(y[i]-r[i])<limit);}
   at+=n;
   if(step==450||step==799)CHECK(!single.phaseBusy()&&!blocks.phaseBusy());
  }
 }
 return EXIT_SUCCESS;}

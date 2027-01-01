#include <chrono>
#include <array>
#include <algorithm>
#include <OutputProcessing/OutputProcessing.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(int argc,char**){using namespace synthyboy::dsp;OutputProcessing o;CHECK(o.prepare(48000));OutputConfig c;OutputProcessing::PreparedOutput p;CHECK(OutputProcessing::prepareOutput(c,p));o.applyPrepared(p,0);auto in=o.input(.5,-.25);auto y=o.finish(in.left,in.right,.5,-.25);CHECK(y.left==.5&&y.right==-.25);
 c.width=0;c.midGainDb=6;c.autoGainDb=-6;CHECK(OutputProcessing::prepareOutput(c,p));o.applyPrepared(p,0);in=o.input(1,0);y=o.finish(in.left,in.right,1,0);CHECK(std::abs(y.left-.5)<1e-12&&y.left==y.right);
 c={};c.swap=true;CHECK(OutputProcessing::prepareOutput(c,p));o.applyPrepared(p,0);in=o.input(.5,-.25);y=o.finish(in.left,in.right,.5,-.25);CHECK(y.left==-.25&&y.right==.5);
 LimiterConfig l;l.enabled=true;l.lookaheadMs=1;l.thresholdDb=l.ceilingDb=-6;CHECK(o.configureLimiter(l)&&o.latency()==48);c={};c.bypass=true;CHECK(OutputProcessing::prepareOutput(c,p));o.applyPrepared(p,0);in=o.input(2,1);y=o.finish(in.left,in.right,2,1);CHECK(y.left==0&&y.right==0);for(int i=1;i<=48;++i){in=o.input(0,0);y=o.finish(in.left,in.right,0,0);}CHECK(y.left==2&&y.right==1);CHECK(o.configureDither(16));CHECK(!o.configureDither(12));
 // Monitor: L / R / M / S replace both output channels by that component (the same law as midSide()).
 {OutputProcessing m;CHECK(m.prepare(48000));const struct {OutputMonitor mode;double l,r;} cases[]={{OutputMonitor::Left,.5,.5},{OutputMonitor::Right,-.25,-.25},{OutputMonitor::Mid,.125,.125},{OutputMonitor::Side,.375,.375},{OutputMonitor::Off,.5,-.25}};
  for(const auto& k:cases){OutputConfig mc;mc.monitor=k.mode;OutputProcessing::PreparedOutput mp;CHECK(OutputProcessing::prepareOutput(mc,mp));m.applyPrepared(mp,0);auto mi=m.input(.5,-.25);auto my=m.finish(mi.left,mi.right,.5,-.25);CHECK(std::abs(my.left-k.l)<1e-12&&std::abs(my.right-k.r)<1e-12);}}
 // Whole-EQ Delta: outputs wet - dry when delta=true and bypass=false; bypass overrides delta.
 {OutputProcessing dp;CHECK(dp.prepare(48000));OutputConfig dc;dc.delta=true;OutputProcessing::PreparedOutput dprep;CHECK(OutputProcessing::prepareOutput(dc,dprep));dp.applyPrepared(dprep,0);
  auto dy=dp.finish(.8,.1,.5,.3);CHECK(std::abs(dy.left-.3)<1e-12&&std::abs(dy.right-(-.2))<1e-12);
  dc.bypass=true;CHECK(OutputProcessing::prepareOutput(dc,dprep));dp.applyPrepared(dprep,0);
  dy=dp.finish(.8,.1,.5,.3);CHECK(std::abs(dy.left-.5)<1e-12&&std::abs(dy.right-.3)<1e-12);}

 // Independent matrix: gain -> M/S -> swap -> balance -> polarity and output compensation.
 for(double balance:{-1.,-.25,0.,.75,1.})for(double width:{0.,100.,150.})for(bool swap:{false,true}){
  OutputProcessing chain;CHECK(chain.prepare(48000));
  OutputConfig cfg;cfg.inputGainDb=6;cfg.outputGainDb=-3;cfg.autoGainDb=1;cfg.midGainDb=2;cfg.sideGainDb=-4;
  cfg.invertPolarity=true;cfg.width=width;cfg.balance=balance;cfg.swap=swap;
  CHECK(OutputProcessing::prepareOutput(cfg,p));chain.applyPrepared(p,0);
  auto a=chain.input(.25,-.125);auto out=chain.finish(a.left,a.right,0,0);
  const double mid=.0625*std::pow(10.,6./20),side=.1875*width/100*(swap?-1:1);
  CHECK(std::abs(out.left+(mid+side)*std::min(1.,1.-balance))<1e-12);
  CHECK(std::abs(out.right+(mid-side)*std::min(1.,1.+balance))<1e-12);
 }
 for(double rate:{44100.,48000.,96000.})for(int bits:{0,16,24}){
  OutputProcessing chain;CHECK(chain.prepare(rate)&&chain.configureLimiter(l)&&chain.configureDither(bits));
  OutputConfig cfg;cfg.outputGainDb=12;cfg.monitor=OutputMonitor::Mid;
  CHECK(OutputProcessing::prepareOutput(cfg,p));chain.applyPrepared(p,0);
  const double limit=std::pow(10.,-6./20)+(bits?1.5/std::ldexp(1.,bits-1):0.);
  double peak=0;
  for(int j=0;j<4096;++j){
   auto v=chain.finish(j%2?-1.:1.,j%2?-1.:1.,0,0);
   CHECK(std::abs(v.left-v.right)<1e-12&&std::abs(v.left)<=limit+1e-12);
   peak=std::max(peak,std::abs(v.left));
  }
  CHECK(peak>.5);
  chain.reset();cfg.bypass=true;cfg.monitor=OutputMonitor::Off;
  CHECK(OutputProcessing::prepareOutput(cfg,p));chain.applyPrepared(p,0);
  for(std::size_t j=0;j<=chain.latency()+1;++j){
   const auto v=chain.finish(0,0,j?0:.75,j?0:-.5);
   CHECK(v.left==(j==chain.latency()?.75:0)&&v.right==(j==chain.latency()?-.5:0));
  }
 }
 // A limiter of another mode and lookahead takes the place of the running one: the delay stays, a signal under the ceiling passes
 // unchanged throughout, a loud one ends at the new ceiling, and the next one waits until the old one is back.
 for(bool interrupted:{false,true}){
  LimiterConfig from,to;from.enabled=to.enabled=true;from.thresholdDb=from.ceilingDb=-1;from.lookaheadMs=5;to.lookaheadMs=1;to.mode=LimiterMode::TruePeak;to.thresholdDb=to.ceilingDb=-12;
  OutputProcessing chain;CHECK(chain.prepare(48000)&&chain.configureLimiter(from,std::size_t{400})&&chain.latency()==400);
  CHECK(!chain.limiterBusy()&&!chain.prepareLimiterControls(to));
  auto* next=chain.submitLimiter(to);CHECK(next&&chain.limiterBusy()&&!chain.submitLimiter(from)&&chain.prepareLimiterControls(to));
  const auto in=[](int i){return .1*std::sin(.05*i);};
  int done=0;
  for(int i=0;i<3000;++i){
   if(i==1000){chain.exchangeLimiter(next,240);CHECK(chain.limiterWaiting()&&chain.exchangeSamples()==640);}
   if(i==1100)chain.startLimiter();
   if(interrupted&&i==1200)chain.reset();
   const auto v=chain.finish(in(i),in(i),0,0);
   const int since=interrupted&&i>=1200?1200:0;
   CHECK(std::abs(v.left-(i-400>=since?in(i-400):0.))<1e-9);
   if(!done&&i>=1000&&!chain.limiterBusy())done=i;
  }
  CHECK(done==(interrupted?1200:1100+640-1)&&chain.latency()==400);
  double peak=0;for(int i=0;i<4000;++i)peak=std::max(peak,std::abs(chain.finish(.9,.9,0,0).left));
  const double ceiling=std::pow(10.,-12./20);CHECK(peak<=ceiling&&peak>.88*ceiling&&chain.submitLimiter(from));
  LimiterConfig longer=from;longer.lookaheadMs=20;OutputProcessing tight;CHECK(tight.prepare(48000)&&tight.configureLimiter(to)&&!tight.submitLimiter(longer)&&!tight.limiterBusy());
 }
 // Dither pauses after 0.7 s of silence on both channels and is back with the first sample of a signal.
 {
  OutputProcessing chain;CHECK(chain.prepare(48000)&&chain.configureDither(16));
  OutputProcessing::PreparedOutput flat;CHECK(OutputProcessing::prepareOutput({},flat));chain.applyPrepared(flat,0);
  const auto noise=[&](int samples,double l,double r){double sum=0;for(int i=0;i<samples;++i){const auto v=chain.finish(l,r,0,0);sum+=std::abs(v.left)+std::abs(v.right);}return sum;};
  CHECK(noise(33000,0,1e-12)>0);
  CHECK(noise(48000,0,0)>0&&noise(48000,1e-12,0)==0);
  CHECK(noise(48000,0,2e-9)>0&&noise(48000,0,0)>0&&noise(1000,0,0)==0);
 }
 if(argc>1){
  OutputProcessing chain;CHECK(chain.prepare(48000)&&chain.configureLimiter(l)&&chain.configureDither(24));
  std::array<double,1001> times{};double sum=0;
  for(int j=-100;j<int(times.size());++j){
   auto start=std::chrono::steady_clock::now();
   for(int k=0;k<128;++k){auto v=chain.input(.02*k,-.01*k);sum+=chain.finish(v.left,v.right,0,0).left;}
   if(j>=0)times[j]=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count();
  }
  std::sort(times.begin(),times.end());std::cout<<times[500]<<" "<<times[990]<<" "<<times.back()<<" "<<sum<<"\n";
 }
 return EXIT_SUCCESS;}

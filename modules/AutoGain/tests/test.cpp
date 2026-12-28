#include <AutoGain/AutoGain.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;ParametricEQ eq;CHECK(eq.prepare(48000));auto v=estimatedAutoGain(eq,48000);CHECK(v&&std::abs(*v)<1e-12);BandConfig b;b.gain=6;CHECK(eq.configure(0,b));v=estimatedAutoGain(eq,48000);CHECK(v&&*v<0&&*v>-6);AutoGainCapture c(48000);CHECK(!c.compensationDb());for(int i=0;i<96000;++i){float a=.1f*std::sin(2*pi*997*i/48000);CHECK(c.process(a,a,2*a,2*a));}v=c.compensationDb();CHECK(v&&std::abs(*v+20*std::log10(2.))<1e-7);c.reset();CHECK(!c.compensationDb());
 b.frequency=1000;b.q=1;b.enabled=true;CHECK(eq.configure(0,b));
 const auto estimate=estimatedAutoGain(eq,48000);
 CHECK(estimate&&std::abs(*estimate+1.444558)<1e-3);
 for(int kind=0;kind<4;++kind){
  eq.reset();c.reset();
  for(int i=0;i<192000;++i){
   const double t=i/48000.,beat=t*174/60;
   const double notes[]={220.,261.625565,329.627557,391.995436};
   double x=.1*std::sin(2*pi*1000*t);
   if(kind==1)x=.1*std::sin(2*pi*notes[int(beat)%4]*t)*std::exp(-3*std::fmod(beat,1.))
                +.1*std::sin(2*pi*55*t)+.06*std::sin(2*pi*110*t);
   if(kind==2)x=0;
   if(kind==3)x*=.0001;
   double l=x,r=x;CHECK(eq.process(l,r));
   CHECK(c.process(float(x),float(x),float(l),float(r)));
   if(i==19198)CHECK(!c.compensationDb());
  }
  const auto gain=c.compensationDb();
  if(kind==0)CHECK(gain&&std::abs(*gain+6)<.01);
  if(kind==1)CHECK(gain&&std::abs(*gain+.2)<.11);
  if(kind>=2)CHECK(!gain);
  CHECK(estimatedAutoGain(eq,48000)==estimate);
  AutoGainCapture recalled=c;c.reset();
  CHECK(!c.compensationDb()&&recalled.compensationDb()==gain);
 }
 CHECK(!c.process(0,0,NAN,0)&&!c.compensationDb());
 // One gate for both sides: a quiet passage the filters lower under the absolute gate stays in the output mean.
 c.reset();
 for(int i=0;i<192000;++i){
  const bool loud=i<96000;const float in=float((loud?.1:.0316)*std::sin(2*pi*1000*i/48000)),out=loud?in:in*.0001f;
  CHECK(c.process(in,in,out,out));
 }
 const auto paired=c.compensationDb();CHECK(paired&&std::abs(*paired-10*std::log10(1.1))<.06);
 // Longer than the former ten minute capacity.
 AutoGainCapture longer(8000);for(int i=0;i<8000*620;++i){const float x=.1f*std::sin(2*pi*997*(i%8000)/8000);CHECK(longer.process(x,x,x*.5f,x*.5f));}
 const auto late=longer.compensationDb();CHECK(late&&std::abs(*late-20*std::log10(2.))<1e-5);
 CHECK(clampCompensation(-100)==-18&&clampCompensation(100)==18);
return EXIT_SUCCESS;}

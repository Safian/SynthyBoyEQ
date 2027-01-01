#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <SidechainDetector/SidechainDetector.h>
using namespace synthyboy::dsp;
int main(){
SidechainDetector d;CHECK(d.configure(48000,0,0,0,0));CHECK(d.process(-.5)==.5);CHECK(d.configure(48000,200,0,0,0));double a=0;for(int i=0;i<10000;++i)a=d.process(1);CHECK(a<1e-10);CHECK(!d.configure(48000,0,25000,0,0));
CHECK(d.configure(48000,0,0,0,0,DetectorMode::RMS));auto z=d.processDetailed(-.5);CHECK(z.filtered==-.5&&z.level==z.envelope&&z.level>0&&z.level<.5);
 // The gain law reads the level before attack and release, a meter the one with them.
 CHECK(d.configure(48000,0,0,10,100));z=d.processDetailed(-.5);CHECK(z.level==.5&&z.envelope<.01&&d.level()==z.envelope);CHECK(d.configure(48000,0,0,0,0,DetectorMode::Peak,BiquadCoefficients{.5,0,0,0,0}));z=d.processDetailed(-.8);CHECK(z.filtered==-.4&&z.level==.4);
 // An independent prewarped Butterworth magnitude, no DSP coefficients reused.
 for(double fs:{44100.,48000.,96000.})
 for(double hp:{0.,400.,6000.})   // 6000 Hz: above the LPF, both cuts still work
 for(double lp:{0.,4000.})
 for(bool linked:{false,true})
 for(double f:{50.,400.,1000.,4000.,12000.}){
  const double scale=linked?.5:1.;
  std::optional<BiquadCoefficients> band;
  if(linked)band=BiquadCoefficients{scale,0,0,0,0};
  CHECK(d.configure(fs,hp,lp,0,0,DetectorMode::Peak,band));
  double expected=scale;
  if(hp)expected*=std::abs(lowCut(fs,hp,std::sqrt(.5))->response(2*pi*f/fs));
  if(lp)expected*=std::abs(highCut(fs,lp,std::sqrt(.5))->response(2*pi*f/fs));
  double energy=0;
  const int count=int(fs/10);
  for(int n=0;n<2*count;++n){
   const auto result=d.processDetailed(std::sin(2*pi*f*n/fs));
   CHECK(result.level==std::abs(result.filtered));
   if(n>=count)energy+=result.filtered*result.filtered;
  }
  CHECK(std::abs(std::sqrt(2*energy/count)-expected)<1e-10);
  // Invalid configuration leaves the filter untouched.
  auto copy=d;
  CHECK(!d.configure(fs,-1,400,0,0));
  CHECK(d.processDetailed(.25).filtered==copy.processDetailed(.25).filtered);
  CHECK(d.process(NAN)==0&&d.process(0)==0);
 }
 // A block gives the samples of the detector one by one, for one or two of them.
 for(double hp:{0.,200.})for(double lp:{0.,3000.})for(bool linked:{false,true}){
  SidechainDetector one,two,left,right,mono;std::optional<BiquadCoefficients> band;if(linked)band=*highCut(48000,1000,2);
  for(auto* d:{&one,&two,&left,&right,&mono})CHECK(d->configure(48000,hp,lp,0,0,DetectorMode::Peak,band));
  for(int block=0;block<40;++block){
   double x[8],y[8],a[8],b[8],c[8];const int n=1+block%8;
   for(int i=0;i<n;++i){x[i]=std::sin(.3*(8*block+i));y[i]=std::cos(1.7*(8*block+i));}
   SidechainDetector::filterStereo(left,right,x,y,a,b,n);mono.filter(x,c,n);
   for(int i=0;i<n;++i){const double p=one.processDetailed(x[i]).filtered,q=two.processDetailed(y[i]).filtered;CHECK(std::abs(a[i]-p)<1e-12&&std::abs(b[i]-q)<1e-12&&std::abs(c[i]-p)<1e-12);}
  }
 }
return EXIT_SUCCESS;
}

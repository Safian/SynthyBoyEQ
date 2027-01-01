#include <cstdlib>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <limits>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <SpectralDynamics/SpectralDynamics.h>
using namespace synthyboy::dsp;
namespace {
constexpr double pi=3.14159265358979323846;
// Repeatable white noise, uniform in [-1,1).
struct Noise {std::uint32_t state=1;double operator()(){state=state*1664525u+1013904223u;return state/2147483648.-1.;}};
// Mean gain of the bins between low and high Hz over the frames of the last three quarters of a run.
template<class Signal> double meanGain(std::size_t n,const SpectralConfig& c,Signal signal,double low,double high){
 SpectralDynamics p(n,48000);if(!p.configure(c))return 1;
 double total=0;std::size_t count=0;std::uint64_t seen=0;
 for(std::size_t i=0;i<192000;++i){p.process(signal(i));if(i<48000||p.completedFrames()==seen)continue;seen=p.completedFrames();
  for(std::size_t k=0;k<=n/2;++k){const double hz=k*48000./n;if(hz>=low&&hz<=high){total+=p.gainDb()[k];++count;}}}
 return total/count;
}
}
int main(){
SpectralDynamics s(128,48000);SpectralConfig c;c.rangeDb=0;CHECK(s.configure(c));std::vector<double> x(1024);for(std::size_t i=0;i<x.size();++i)x[i]=std::sin(i*.18)*.3+std::cos(i*.31)*.1;for(std::size_t i=0;i<x.size()+128;++i){double y=s.process(i<x.size()?x[i]:0);CHECK(std::abs(y-(i>=128?x[i-128]:0))<2e-6);}s.reset();c.thresholdDb=-50;c.rangeDb=-12;c.attackMs=0;c.releaseMs=0;c.ratio=100;CHECK(s.configure(c));double in=0,out=0;for(int i=0;i<4096;++i){double a=std::sin(2*3.14159265358979323846*8*i/128.);double b=s.process(a);if(i>1024){in+=a*a;out+=b*b;}}CHECK(out<in*.2);CHECK(s.gainDb()[8]<-10);c.ratio=0;CHECK(!s.configure(c));

for(std::size_t size:{16u,64u,256u,1024u}){SpectralDynamics other(size,44100);SpectralConfig flat;flat.rangeDb=0;CHECK(other.configure(flat));for(std::size_t i=0;i<size*3;++i)CHECK(std::abs(other.process(i==0?1.:0.)-(i==size?1.:0.))<2e-6);other.reset();for(std::size_t i=0;i<size*2;++i)CHECK(other.process(0)==0);}
// Density is continuous frequency-neighborhood gain smoothing, clipped to band.
SpectralDynamics narrow(128,48000),wide(128,48000),half(128,48000);SpectralConfig dense;dense.thresholdDb=-35;dense.rangeDb=-12;dense.attackMs=0;dense.releaseMs=0;dense.ratio=100;dense.lowHz=2000;dense.highHz=6000;CHECK(narrow.configure(dense));dense.density=0;CHECK(wide.configure(dense));dense.density=.5;CHECK(half.configure(dense));
for(int i=0;i<4096;++i){double sample=std::sin(2*3.14159265358979323846*8*i/128.);narrow.process(sample);wide.process(sample);half.process(sample);}
CHECK(narrow.gainDb()[8]<-10&&std::abs(narrow.gainDb()[8]-wide.gainDb()[8])<1e-9&&wide.gainDb()[14]<narrow.gainDb()[14]);CHECK(wide.gainDb()[0]==0&&wide.gainDb()[22]==0);for(double g:wide.gainDb())CHECK(g>=-12&&g<=0);CHECK(std::isfinite(half.gainDb()[8]));dense.density=1.1;CHECK(!wide.configure(dense));
for(double density:{0.,.5,1.}){SpectralDynamics flat(128,48000);SpectralConfig z;z.density=density;z.rangeDb=0;CHECK(flat.configure(z));for(std::size_t i=0;i<512;++i)CHECK(std::abs(flat.process(i==0?1.:0.)-(i==128?1.:0.))<2e-6);}
// Shared spectral gain preserves a fixed inter-channel ratio, even when only one channel exceeds threshold.
SpectralDynamics sl(128,48000),sr(128,48000);SpectralConfig link;link.stereoLink=true;link.thresholdDb=-30;link.rangeDb=-18;link.ratio=10;link.attackMs=0;link.releaseMs=0;CHECK(sl.configure(link)&&sr.configure(link));double energy=0;
for(int i=0;i<4096;++i){double l=.8*std::sin(2*3.14159265358979323846*8*i/128.),r=l*.05;SpectralDynamics::processStereo(sl,sr,l,r);CHECK(std::abs(r-.05*l)<2e-6);energy+=l*l;}
CHECK(energy>0&&sl.gainDb()[8]<-10&&sl.gainDb()==sr.gainDb());sl.reset();sr.reset();for(int i=0;i<256;++i){double l=0,r=0;SpectralDynamics::processStereo(sl,sr,l,r);CHECK(l==0&&r==0);}
SpectralDynamics manual(128,48000),automatic(128,48000);SpectralConfig adaptive;adaptive.thresholdDb=-40;adaptive.rangeDb=-18;adaptive.ratio=10;adaptive.attackMs=100;CHECK(manual.configure(adaptive));adaptive.autoTiming=true;CHECK(automatic.configure(adaptive));for(int i=0;i<64;++i){const double x=std::sin(2*3.14159265358979323846*8*i/128.);manual.process(x);automatic.process(x);}CHECK(automatic.gainDb()[8]<manual.gainDb()[8]);
SpectralDynamics side(128,48000);SpectralConfig sc;sc.externalSidechain=true;sc.thresholdDb=-35;sc.rangeDb=-12;sc.attackMs=sc.releaseMs=0;sc.ratio=100;CHECK(side.configure(sc));
for(int i=0;i<1024;++i){double x=std::cos(2*3.14159265358979323846*8*i/128.),silent=0;side.process(x,&silent);}CHECK(side.gainDb()[8]==0);
for(int i=0;i<1024;++i){double x=std::cos(2*3.14159265358979323846*8*i/128.);side.process(.1*x,&x);}CHECK(side.gainDb()[8]<-10);
for(int i=0;i<256;++i){side.process(.1);}CHECK(side.gainDb()[8]==0);
SpectralDynamics exL(128,48000),exR(128,48000);sc.stereoLink=true;CHECK(exL.configure(sc)&&exR.configure(sc));for(int i=0;i<1024;++i){double s=std::cos(2*3.14159265358979323846*8*i/128.),z=0,l=.1*s,r=.05*s;SpectralDynamics::processStereo(exL,exR,l,r,&z,&s);CHECK(std::abs(r-.5*l)<2e-6);}CHECK(exL.gainDb()[8]<-10&&exL.gainDb()==exR.gainDb());
// Gain conversion covers table boundaries and the full signed gain range.
for(int step=0;step<=4096;++step){
 const double db=-30.+60.*step/4096.;
 const double expected=std::pow(10.,db/20.);
 CHECK(std::abs(spectral_detail::gainMath.linearGain(db)-expected)<expected*4e-15);
 for(int exponent:{-50,-30,0,20,100,1023}){
  const double amplitude=std::ldexp(1.+step/4097.,exponent);
  CHECK(std::abs(spectral_detail::gainMath.levelDb(amplitude)-20.*std::log10(amplitude))<2e-12);
 }
}
// A unity frame remains exactly N samples behind when it meets a filtered
// frame or a new reset. The direct-DFT check above covers the mixed slices.
{
 constexpr std::size_t n=8192;
 SpectralDynamics delayed(n,44100);
 SpectralConfig unity;
 unity.rangeDb=0.;
 CHECK(delayed.configure(unity)&&delayed.latency()==n);
 for(std::size_t i=0;i<2*n;++i){
  auto pulse=[&](std::size_t j){return j==63||j==64||j==n/2-1||j==n/2||j==n-1?1.:0.;};
  CHECK(std::abs(delayed.process(pulse(i))-(i>=n?pulse(i-n):0.))<2e-6);
 }
 delayed.reset();
 for(std::size_t i=0;i<n;++i)CHECK(delayed.process(0.)==0.);
}
// An idle stage is the delayed input to better than -120 dB, with either overlap. An unknown overlap is refused.
for(std::size_t overlap:{2u,4u})for(std::size_t n:{512u,8192u}){
 SpectralDynamics idle(n,44100,overlap);SpectralConfig flat;flat.rangeDb=0;CHECK(idle.configure(flat)&&idle.latency()==n&&idle.hop()==n/overlap);
 Noise noise;std::vector<double> x(3*n);for(auto& v:x)v=.9*noise();
 for(std::size_t i=0;i<x.size();++i)CHECK(std::abs(idle.process(x[i])-(i>=n?x[i-n]:0.))<5e-7);
}
bool refused=false;try{SpectralDynamics bad(64,48000,3);}catch(const std::invalid_argument&){refused=true;}CHECK(refused);
// Each completed frame against direct DFT analysis, an independent band-level and soft-knee gain law, and overlap-add.
for(std::size_t overlap:{2u,4u})for(std::size_t n:{64u,256u,2048u,8192u})for(double fs:{44100.,96000.}){
 if(n>256&&fs>44100)continue;
 SpectralDynamics processor(n,fs,overlap);
 SpectralConfig conf;conf.thresholdDb=-29;conf.rangeDb=-18;conf.ratio=4;conf.attackMs=conf.releaseMs=0;
 CHECK(processor.configure(conf));
 const std::size_t hop=n/overlap;
 std::vector<double> window(n),input(3*n),reference(4*n),gain(n/2+1),power(n/2+1);
 std::vector<std::complex<double>> spectrum(n);
 // From 2048 samples up the first and the last n/64 samples have no weight, and the squared windows of the frames still add up to overlap/2.
 const std::size_t slack=n<2048?0:n/64;CHECK(processor.slack()==slack);
 const auto hann=[&](std::size_t i){return i<slack||i>=n-slack?0.:std::pow(std::sin(pi*(i-slack)/(n-2*slack)),2);};
 for(std::size_t i=0;i<n;++i){double sum=0;for(std::size_t j=0;j<overlap;++j)sum+=hann((i+j*hop)%n);window[i]=std::sqrt(hann(i)/sum*overlap/2);}
 const FFT fft(n);
 for(std::size_t i=0;i<input.size();++i)input[i]=i<n?.3*std::cos((n>256?.04:.47)*i):0.;   // the long frames: below the bins that lie between two points
 for(std::size_t sample=0;sample<input.size();++sample){
  CHECK(std::abs(processor.process(input[sample])-reference[sample])<2e-5);
  const auto end=sample+1;
  CHECK(processor.completedFrames()==end/hop);
  if(end%hop){CHECK(processor.gainDb()==gain||hop-end%hop<=slack);continue;}
  // The long frames take the transform that its own test compares with the direct sum.
  for(std::size_t i=0;n>256&&i<n;++i){const auto position=static_cast<int>(end+i)-static_cast<int>(n);spectrum[i]=position>=0?input[static_cast<std::size_t>(position)]*window[i]:0.;}
  if(n>256)CHECK(fft.transform(spectrum.data(),n));
  for(std::size_t k=0;n<=256&&k<n;++k){
   spectrum[k]={};
   for(std::size_t i=0;i<n;++i){
    const auto position=static_cast<int>(end+i)-static_cast<int>(n);
    if(position>=0)spectrum[k]+=input[static_cast<std::size_t>(position)]*window[i]*std::polar(1.,-2*pi*k*i/n);
   }
  }
  for(std::size_t k=0;k<=n/2;++k)power[k]=std::norm(spectrum[k]);
  for(std::size_t k=0;k<gain.size();++k){
   const double width=std::max(3.,k*(std::pow(2.,1./12)-std::pow(2.,-1./12)));
   const double lo=std::max(0.,k+.5-width/2),hi=std::min(n/2+1.,k+.5+width/2);
   double band=0;for(std::size_t j=0;j<=n/2;++j)band+=power[j]*std::max(0.,std::min(hi,j+1.)-std::max(lo,double(j)));
   if(k>=128){gain[k]=processor.gainDb()[k];continue;}   // the law runs on points there
   const double x=10*std::log10(std::max(band*8/(double(n)*n),1e-30))+29;
   const double over=x>=3?x:x>-3?(x+3)*(x+3)/12:0;
   gain[k]=-std::min(.75*over,18.);
   CHECK(std::abs(processor.gainDb()[k]-gain[k])<2e-3);
   gain[k]=processor.gainDb()[k];
  }
  if(n>256){
   for(std::size_t k=0;k<n;++k)spectrum[k]*=std::pow(10.,gain[std::min(k,n-k)]/20.);
   CHECK(fft.transform(spectrum.data(),n,true));
   for(std::size_t i=0;i<n;++i)reference[end+i]+=spectrum[i].real()*window[i]*2./overlap;
  }
  for(std::size_t i=0;n<=256&&i<n;++i){
   std::complex<double> sum{};
   for(std::size_t k=0;k<n;++k)sum+=spectrum[k]*std::pow(10.,gain[std::min(k,n-k)]/20.)*std::polar(1.,2*pi*k*i/n);
   reference[end+i]+=sum.real()*window[i]*2./overlap/n;
  }
 }
}
// Above 128 bins the law runs on points; the bins between them stay within 0.3 dB of the law at the bin itself.
{
 const std::size_t n=8192;SpectralDynamics p(n,48000);SpectralConfig c;c.autoThreshold=false;c.thresholdDb=-38;c.rangeDb=-30;c.ratio=4;c.density=1;c.attackMs=c.releaseMs=0;CHECK(p.configure(c));
 std::uint32_t seed=7;std::vector<double> x(n);
 for(std::size_t i=0;i<x.size();++i){seed=seed*1664525u+1013904223u;x[i]=.2*(seed/2147483648.-1.)+.1*std::sin(1.9*double(i));p.process(x[i]);}
 double lowest=0;
 for(std::size_t k:{200u,301u,777u,1503u,2470u,2477u,2487u,2601u,3333u,4001u}){
  const double width=k*(std::pow(2.,1./12)-std::pow(2.,-1./12)),lo=k+.5-width/2,hi=std::min(n/2+1.,k+.5+width/2);
  double band=0;
  for(std::size_t j=std::size_t(lo);j<=n/2&&double(j)<hi;++j){
   const auto turn=std::polar(1.,-2*pi*double(j)/n);std::complex<double> z=1,sum=0;
   for(std::size_t i=0;i<n;++i){sum+=x[i]*std::sin(pi*double(i)/n)*z;z*=turn;}
   band+=std::norm(sum)*(std::min(hi,j+1.)-std::max(lo,double(j)));
  }
  const double over=10*std::log10(band*8/(double(n)*n))+38,want=over>=3?-.75*over:over>-3?-.75*(over+3)*(over+3)/12:0;
  CHECK(std::abs(p.gainDb()[k]-std::max(-30.,want))<.3);lowest=std::min(lowest,want);
 }
 CHECK(lowest<-6);
}
// Adaptive: a steady resonance keeps its reduction within 1 dB for 10 s, and silence leaves no start-up burst.
{
 SpectralDynamics adaptive(2048,48000);SpectralConfig c;c.autoThreshold=true;c.rangeDb=-30;CHECK(adaptive.configure(c));
 Noise noise;const std::size_t bin=128; // 3 kHz
 const auto signal=[&](std::size_t i){return .3*std::sin(2*pi*3000.*i/48000.)+.003*noise();};
 for(std::size_t i=0;i<24000;++i)CHECK(adaptive.process(0.)==0.);
 double onset=0,low=0,high=-100;
 for(std::size_t i=0;i<528000;++i){adaptive.process(signal(i));const double g=adaptive.gainDb()[bin];
  onset=std::min(onset,g);if(i>=48000){low=std::min(low,g);high=std::max(high,g);}}
 CHECK(high<-8&&high-low<1&&onset>low-1);
}
// Plain noise is not a resonance.
{
 SpectralConfig c;c.autoThreshold=true;c.rangeDb=-30;Noise noise;
 CHECK(meanGain(2048,c,[&](std::size_t){return .2*noise();},1000,8000)>-.1);
}
// The absolute threshold reads the same at 1024 and 8192, for a tone and for noise.
{
 SpectralConfig c;c.thresholdDb=-30;c.rangeDb=-30;c.attackMs=c.releaseMs=100;
 for(double hz:{3000.,3023.4375}){
  const auto tone=[&](std::size_t i){return .25*std::sin(2*pi*hz*i/48000.);};
  double peak[2];std::size_t at=0;
  for(std::size_t n:{1024u,8192u}){SpectralDynamics p(n,48000);CHECK(p.configure(c));for(std::size_t i=0;i<96000;++i)p.process(tone(i));
   peak[at++]=*std::min_element(p.gainDb().begin(),p.gainDb().end());}
  CHECK(peak[0]<-8&&std::abs(peak[0]-peak[1])<1);
 }
 c.thresholdDb=-40;double mean[2];std::size_t at=0;
 for(std::size_t n:{1024u,8192u}){Noise noise;mean[at++]=meanGain(n,c,[&](std::size_t){return .2*noise();},3000,8000);}
 CHECK(mean[0]<-2&&std::abs(mean[0]-mean[1])<1);
}
// Density widens a cut and keeps its depth. The knee is soft.
{
 const auto tone=[](std::size_t i){return std::sin(2*pi*3000.*i/48000.);};
 SpectralConfig c;c.thresholdDb=-12;c.rangeDb=-30;c.attackMs=c.releaseMs=0;
 SpectralDynamics narrow(2048,48000),wide(2048,48000),knee(2048,48000);CHECK(narrow.configure(c));c.density=0;CHECK(wide.configure(c));
 c.density=1;c.thresholdDb=0;CHECK(knee.configure(c));
 for(std::size_t i=0;i<16384;++i){narrow.process(tone(i));wide.process(tone(i));knee.process(tone(i));}
 CHECK(std::abs(narrow.gainDb()[128]-wide.gainDb()[128])<1e-9&&narrow.gainDb()[128]<-5);
 CHECK(narrow.gainDb()[160]==0&&wide.gainDb()[160]<-2&&wide.gainDb()[160]>wide.gainDb()[128]);
 CHECK(std::abs(knee.gainDb()[128]+.375)<.05);
}
// Auto Range is a depth limit from the excess over the neighbourhood, not a second attack.
{
 SpectralDynamics automatic(2048,48000),manual(2048,48000);SpectralConfig c;c.thresholdDb=-40;c.rangeDb=-18;c.attackMs=c.releaseMs=0;
 CHECK(manual.configure(c));c.autoRange=true;CHECK(automatic.configure(c));
 for(std::size_t i=0;i<4096;++i){const double x=.5*std::sin(2*pi*3000.*i/48000.);automatic.process(x);manual.process(x);CHECK(automatic.gainDb()[128]==manual.gainDb()[128]);}
 CHECK(automatic.gainDb()[128]<-12);
 Noise a,m;const double free=meanGain(2048,c,[&](std::size_t){return .5*a();},1000,8000);c.autoRange=false;
 const double fixed=meanGain(2048,c,[&](std::size_t){return .5*m();},1000,8000);CHECK(fixed<-6&&free>-5);
}
// Low and High limit the processing, with a smooth edge of a third of an octave.
{
 SpectralDynamics p(2048,48000);SpectralConfig c;c.thresholdDb=-180;c.rangeDb=-12;c.attackMs=c.releaseMs=0;c.lowHz=1000;c.highHz=4000;CHECK(p.configure(c));
 Noise noise;for(std::size_t i=0;i<4096;++i)p.process(.3*noise());
 const auto& g=p.gainDb();CHECK(g[33]==0&&g[37]<0&&g[37]>-12&&g[43]==-12&&g[170]==-12&&g[192]<0&&g[192]>-12&&g[216]==0);
}
// Delta is the aligned dry signal minus the processed one; switching it, or bypass, while playing does not click.
{
 constexpr std::size_t n=1024;
 SpectralDynamics processed(n,48000),removed(n,48000),switched(n,48000);SpectralConfig c;c.thresholdDb=-40;c.rangeDb=-18;c.ratio=10;CHECK(processed.configure(c)&&switched.configure(c));
 c.delta=true;CHECK(removed.configure(c));const auto delta=*switched.prepareConfig(c);c.delta=false;const auto normal=*switched.prepareConfig(c);c.bypass=true;const auto bypass=*switched.prepareConfig(c);
 std::vector<double> x(48000);for(std::size_t i=0;i<x.size();++i)x[i]=.5*std::sin(2*pi*200.*i/48000.);
 double previous=0,before=0,curve=0;
 for(std::size_t i=0;i<x.size();++i){
  const double dry=i>=n?x[i-n]:0;
  CHECK(std::abs(processed.process(x[i])+removed.process(x[i])-dry)<1e-5);
  if(i==8001)CHECK(switched.schedule(delta));
  if(i==16001)CHECK(switched.schedule(normal));
  if(i==24001)CHECK(switched.schedule(bypass));
  const double y=switched.process(x[i]);
  if(i>4000)curve=std::max(curve,std::abs(y-2*previous+before));
  if(i>40000)CHECK(std::abs(y-dry)<1e-6);
  before=previous;previous=y;
 }
 CHECK(curve<.002);
}
// Non-finite and absurd samples leave no lasting damage, mono or stereo.
{
 constexpr std::size_t n=256;
 SpectralDynamics l(n,48000),r(n,48000);SpectralConfig c;c.thresholdDb=-30;c.autoThreshold=true;CHECK(l.configure(c)&&r.configure(c));
 const double bad[]={std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),1e300};
 for(std::size_t i=0;i<4096;++i){double a=i>=600&&i<603?bad[i-600]:.01*std::sin(.3*i),b=a;SpectralDynamics::processStereo(l,r,a,b);
  CHECK(std::isfinite(a)&&std::isfinite(b));if(i>2048)CHECK(std::abs(a)>0||std::abs(.01*std::sin(.3*(i-n)))<1e-6);}
 l.reset();r.reset();c.autoThreshold=false;c.rangeDb=0;CHECK(l.configure(c));
 for(std::size_t i=0;i<4096;++i){const double y=l.process(i==600?bad[2]:.01*std::sin(.3*i));if(i>600+2*n)CHECK(std::abs(y-.01*std::sin(.3*(i-n)))<1e-6);}
}
return EXIT_SUCCESS;
}

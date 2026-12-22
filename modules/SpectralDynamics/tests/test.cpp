#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <SpectralDynamics/SpectralDynamics.h>
using namespace synthyboy::dsp;
int main(){
SpectralDynamics s(128,48000);SpectralConfig c;c.rangeDb=0;CHECK(s.configure(c));std::vector<double> x(1024);for(std::size_t i=0;i<x.size();++i)x[i]=std::sin(i*.18)*.3+std::cos(i*.31)*.1;for(std::size_t i=0;i<x.size()+128;++i){double y=s.process(i<x.size()?x[i]:0);CHECK(std::abs(y-(i>=128?x[i-128]:0))<2e-6);}s.reset();c.thresholdDb=-50;c.rangeDb=-12;c.attackMs=0;c.releaseMs=0;c.ratio=100;CHECK(s.configure(c));double in=0,out=0;for(int i=0;i<4096;++i){double a=std::sin(2*3.14159265358979323846*8*i/128.);double b=s.process(a);if(i>1024){in+=a*a;out+=b*b;}}CHECK(out<in*.2);CHECK(s.gainDb()[8]<-10);c.ratio=0;CHECK(!s.configure(c));

for(std::size_t size:{16u,64u,256u,1024u}){SpectralDynamics other(size,44100);SpectralConfig flat;flat.rangeDb=0;CHECK(other.configure(flat));for(std::size_t i=0;i<size*3;++i)CHECK(std::abs(other.process(i==0?1.:0.)-(i==size?1.:0.))<2e-6);other.reset();for(std::size_t i=0;i<size*2;++i)CHECK(other.process(0)==0);}
// Density is continuous frequency-neighborhood gain smoothing, clipped to band.
SpectralDynamics narrow(128,48000),wide(128,48000),half(128,48000);SpectralConfig dense;dense.thresholdDb=-35;dense.rangeDb=-12;dense.attackMs=0;dense.releaseMs=0;dense.ratio=100;dense.lowHz=2000;dense.highHz=6000;CHECK(narrow.configure(dense));dense.density=0;CHECK(wide.configure(dense));dense.density=.5;CHECK(half.configure(dense));
for(int i=0;i<4096;++i){double sample=std::sin(2*3.14159265358979323846*8*i/128.);narrow.process(sample);wide.process(sample);half.process(sample);}
CHECK(narrow.gainDb()[8]<wide.gainDb()[8]);CHECK(wide.gainDb()[0]==0&&wide.gainDb()[17]==0);for(double g:wide.gainDb())CHECK(g>=-12&&g<=0);CHECK(std::isfinite(half.gainDb()[8]));dense.density=1.1;CHECK(!wide.configure(dense));
for(double density:{0.,.5,1.}){SpectralDynamics flat(128,48000);SpectralConfig z;z.density=density;z.rangeDb=0;CHECK(flat.configure(z));for(std::size_t i=0;i<512;++i)CHECK(std::abs(flat.process(i==0?1.:0.)-(i==128?1.:0.))<2e-6);}
// Shared spectral gain preserves a fixed inter-channel ratio, even when only one channel exceeds threshold.
SpectralDynamics sl(128,48000),sr(128,48000);SpectralConfig link;link.stereoLink=true;link.thresholdDb=-30;link.rangeDb=-18;link.ratio=10;link.attackMs=0;link.releaseMs=0;CHECK(sl.configure(link)&&sr.configure(link));double energy=0;
for(int i=0;i<4096;++i){double l=.8*std::sin(2*3.14159265358979323846*8*i/128.),r=l*.05;SpectralDynamics::processStereo(sl,sr,l,r);CHECK(std::abs(r-.05*l)<2e-6);energy+=l*l;}
CHECK(energy>0&&sl.gainDb()[8]<-10&&sl.gainDb()==sr.gainDb());sl.reset();sr.reset();for(int i=0;i<256;++i){double l=0,r=0;SpectralDynamics::processStereo(sl,sr,l,r);CHECK(l==0&&r==0);}
SpectralDynamics manual(128,48000),automatic(128,48000);SpectralConfig adaptive;adaptive.thresholdDb=-40;adaptive.rangeDb=-18;adaptive.ratio=10;adaptive.attackMs=100;CHECK(manual.configure(adaptive));adaptive.autoTiming=true;CHECK(automatic.configure(adaptive));for(int i=0;i<64;++i){const double x=std::sin(2*3.14159265358979323846*8*i/128.);manual.process(x);automatic.process(x);}CHECK(automatic.gainDb()[8]<manual.gainDb()[8]);
// Slow per-bin automatic threshold follows stationary input, responds to sudden excess.
SpectralDynamics reference(128,48000);SpectralConfig adaptiveRef;adaptiveRef.autoThreshold=true;adaptiveRef.rangeDb=-18;adaptiveRef.ratio=10;adaptiveRef.attackMs=0;adaptiveRef.releaseMs=0;CHECK(reference.configure(adaptiveRef));
for(int i=0;i<240000;++i){reference.process(.1*std::cos(2*3.14159265358979323846*8*i/128.));}
CHECK(std::abs(reference.gainDb()[8])<2e-5);
for(int i=0;i<256;++i){reference.process(std::cos(2*3.14159265358979323846*8*i/128.));}
CHECK(reference.gainDb()[8]<-8);reference.reset();for(int i=0;i<256;++i){CHECK(reference.process(0)==0);}CHECK(reference.gainDb()[8]==0);
SpectralDynamics cap(128,48000);adaptiveRef.autoThreshold=false;adaptiveRef.autoRange=true;adaptiveRef.thresholdDb=-60;CHECK(cap.configure(adaptiveRef));for(int i=0;i<128;++i)cap.process(std::cos(2*3.14159265358979323846*8*i/128.));CHECK(cap.gainDb()[8]>-4&&cap.gainDb()[8]<-2.9);for(int i=0;i<144000;++i)cap.process(std::cos(2*3.14159265358979323846*8*i/128.));CHECK(cap.gainDb()[8]<=-17.9&&cap.gainDb()[8]>=-18);adaptiveRef.rangeDb=0;adaptiveRef.autoThreshold=true;CHECK(cap.configure(adaptiveRef));cap.reset();for(int i=0;i<512;++i){CHECK(std::abs(cap.process(i==0?1.:0.)-(i==128?1.:0.))<2e-6);}
SpectralDynamics side(128,48000);SpectralConfig sc;sc.externalSidechain=true;sc.thresholdDb=-35;sc.rangeDb=-12;sc.attackMs=sc.releaseMs=0;sc.ratio=100;CHECK(side.configure(sc));
for(int i=0;i<1024;++i){double x=std::cos(2*3.14159265358979323846*8*i/128.),silent=0;side.process(x,&silent);}CHECK(side.gainDb()[8]==0);
for(int i=0;i<1024;++i){double x=std::cos(2*3.14159265358979323846*8*i/128.);side.process(.1*x,&x);}CHECK(side.gainDb()[8]<-10);
for(int i=0;i<256;++i){side.process(.1);}CHECK(side.gainDb()[8]==0);
SpectralDynamics exL(128,48000),exR(128,48000);sc.stereoLink=true;CHECK(exL.configure(sc)&&exR.configure(sc));for(int i=0;i<1024;++i){double s=std::cos(2*3.14159265358979323846*8*i/128.),z=0,l=.1*s,r=.05*s;SpectralDynamics::processStereo(exL,exR,l,r,&z,&s);CHECK(std::abs(r-.5*l)<2e-6);}CHECK(exL.gainDb()[8]<-10&&exL.gainDb()==exR.gainDb());
// Compare each completed frame with offline analysis/synthesis by direct DFT.
for(std::size_t n:{64u,256u})for(double fs:{44100.,96000.}){
 constexpr double pi=3.14159265358979323846;
 SpectralDynamics processor(n,fs);
 SpectralConfig conf;conf.thresholdDb=-29;conf.rangeDb=-18;conf.ratio=4;
 conf.attackMs=conf.releaseMs=0;conf.density=1;conf.lowHz=20;conf.highHz=20000;
 CHECK(processor.configure(conf));
 std::vector<double> window(n),input(3*n),reference(4*n),gain(n/2+1);
 std::vector<std::complex<double>> spectrum(n);
 double coherent=0;
 for(std::size_t i=0;i<n;++i){window[i]=std::sin(pi*i/n);coherent+=window[i];}
 for(std::size_t i=0;i<input.size();++i)input[i]=i<n?.3*std::cos(.47*i):0.;
 for(std::size_t sample=0;sample<input.size();++sample){
  CHECK(std::abs(processor.process(input[sample])-reference[sample])<2e-5);
  const auto end=sample+1;
  CHECK(processor.completedFrames()==end/(n/2));
  if(end%(n/2)){CHECK(processor.gainDb()==gain);continue;}
  for(std::size_t k=0;k<n;++k){
   spectrum[k]={};
   for(std::size_t i=0;i<n;++i){
    const auto position=static_cast<int>(end+i)-static_cast<int>(n);
    if(position>=0)spectrum[k]+=input[static_cast<std::size_t>(position)]*window[i]*std::polar(1.,-2*pi*k*i/n);
   }
  }
  for(std::size_t k=0;k<gain.size();++k){
   const double hz=k*fs/n,amplitude=(k==0||k==n/2?1.:2.)*std::abs(spectrum[k])/coherent;
   const double level=20*std::log10(std::max(amplitude,1e-15));
   gain[k]=hz>=20&&hz<=20000?-std::min(18.,.75*std::max(0.,level+29)):0.;
   CHECK(std::abs(processor.gainDb()[k]-gain[k])<2e-5);
   gain[k]=processor.gainDb()[k];
  }
  for(std::size_t i=0;i<n;++i){
   std::complex<double> sum{};
   for(std::size_t k=0;k<n;++k)sum+=spectrum[k]*std::pow(10.,gain[std::min(k,n-k)]/20.)*std::polar(1.,2*pi*k*i/n);
   reference[end+i]+=sum.real()*window[i]/n;
  }
 }
}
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
return EXIT_SUCCESS;
}

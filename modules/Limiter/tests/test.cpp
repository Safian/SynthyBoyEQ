#include <Limiter/Limiter.h>
#include <iostream>
#include <cstdlib>
#include <random>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;SlidingPeak p(3);CHECK(p.push(1)==1&&p.push(3)==3&&p.push(2)==3&&p.push(0)==3&&p.push(0)==2&&p.push(0)==0);
 LimiterConfig c;c.enabled=true;c.thresholdDb=c.ceilingDb=-6;c.lookaheadMs=1;c.releaseMs=100;c.channelLink=1;SamplePeakLimiter x(48000,c);CHECK(x.latency()==48);double l=1,r=.25;x.process(l,r);CHECK(l==0&&r==0);for(int i=1;i<=48;++i){l=r=0;x.process(l,r);if(i<48)CHECK(l==0&&r==0);}CHECK(std::abs(l-std::pow(10.,-.3))<1e-12&&std::abs(r-l*.25)<1e-12);
 for(double link:{0.,.5,1.})for(double look:{0.,1.,20.}){c.channelLink=link;c.lookaheadMs=look;SamplePeakLimiter z(48000,c);std::mt19937 rng(44);std::uniform_real_distribution<double>d(-10,10);for(int i=0;i<30000;++i){l=d(rng);r=d(rng);z.process(l,r);CHECK(std::isfinite(l)&&std::isfinite(r)&&std::abs(l)<=std::pow(10.,-.3)+1e-12&&std::abs(r)<=std::pow(10.,-.3)+1e-12);}}
 // Closed-form response to one hot sample. After it leaves the sliding
 // window both gains recover toward one with the specified time constant.
 const double ceiling=std::pow(10.,-.3);
 for(double fs:{44100.,48000.,96000.})for(double link:{0.,.5,1.}){
  c.channelLink=link;c.lookaheadMs=1;c.releaseMs=20;
  SamplePeakLimiter limiter(fs,c);
  const auto delay=static_cast<int>(std::llround(fs*.001));
  const auto timeConstant=static_cast<int>(std::llround(fs*.02));
  CHECK(limiter.latency()==static_cast<std::size_t>(delay));
  for(int n=0;n<=delay+timeConstant;++n){
   l=n==0?1.:.1;r=.1;
   limiter.process(l,r);
   const double residual=std::exp(-std::max(0,n-delay)/(fs*.02));
   const double gL=1-(1-ceiling)*residual,gR=1-link*(1-ceiling)*residual;
   CHECK(std::abs(l-(n<delay?0:(n==delay?1:.1)*gL))<1e-12);
   CHECK(std::abs(r-(n<delay?0:.1*gR))<1e-12);
   const auto reading=limiter.reading();
   CHECK(std::abs(reading.leftReductionDb-20*std::log10(gL))<1e-12);
   CHECK(std::abs(reading.rightReductionDb-20*std::log10(gR))<1e-12);
  }
 }
 // Intersample overshoot exists in a quarter-rate phase-offset tone even when samples fit.
 TruePeakInterpolator raw;double rawPeak=0;for(int i=0;i<1000;++i){double sample=std::sin(3.14159265358979323846*(i+.5)/2);auto m=raw.push(sample);if(i>32)rawPeak=std::max(rawPeak,m.peak);}CHECK(rawPeak>.95);
 // Both readouts share history. Alternate them through multiple wraps and a reset.
 {
  TruePeakInterpolator reference,mixed;
  for(std::size_t n=0;n<8*TruePeakInterpolator::taps;++n){
   if(n==3*TruePeakInterpolator::taps){reference.reset();mixed.reset();}
   const double value=std::sin(.67*n)+std::cos(.29*n);
   const auto expected=reference.push(value);
   if(n%2){
    const auto actual=mixed.push(value);
    CHECK(actual.peak==expected.peak&&actual.bound==expected.bound);
   }else{
    const double bound=mixed.pushBound(value);
    CHECK(bound>=expected.peak&&std::abs(bound-expected.bound)<=2e-5*expected.bound);
   }
  }
 }
 // Re-measure the actual output, not merely the detector's predicted gain.
 c.mode=LimiterMode::TruePeak;c.enabled=true;c.thresholdDb=c.ceilingDb=-6;
 for(double link:{0.,.5,1.})for(double look:{0.,1.,20.}){c.channelLink=link;c.lookaheadMs=look;LookaheadLimiter z(48000,c);CHECK(z.latency()==TruePeakInterpolator::support+static_cast<std::size_t>(std::llround(48*look)));TruePeakInterpolator measuredL,measuredR;std::mt19937 rng(144);std::uniform_real_distribution<double>d(-4,4);for(int i=0;i<10000;++i){l=i<2000?std::sin(3.14159265358979323846*(i+.5)/2):d(rng);r=i<2000?-.3*l:d(rng);z.process(l,r);CHECK(measuredL.push(l).peak<=std::pow(10.,-.3)+1e-12);CHECK(measuredR.push(r).peak<=std::pow(10.,-.3)+1e-12);}}
 // The output chain can reserve an additive sample-error budget without
 // shifting the sample-peak path or changing true-peak delay.
 {
  c.releaseMs=100;c.lookaheadMs=0;c.channelLink=1;
  LookaheadLimiter reference(48000,c),withMargin(48000,c);
  constexpr double sampleError=1.5/32768;
  TruePeakInterpolator model;
  for(std::size_t i=0;i<=reference.latency();++i){
   double baselineL=i==0?2.:0.,baselineR=0,l=baselineL,r=0;
   reference.process(baselineL,baselineR);
   withMargin.process(l,r,sampleError);
   if(i<reference.latency())CHECK(l==0.&&baselineL==0.);
   else CHECK(std::abs(baselineL-l-sampleError*model.maxAbsSum())<1e-12);
  }
 }
 // The steady-state output of this quarter-rate fixture repeats every four
 // samples. Reconstruct the four Fourier terms directly and sweep phase on
 // an independent 4096-point grid, without using TruePeakInterpolator.
 constexpr double pi=3.14159265358979323846;
 for(double fs:{44100.,48000.,96000.})for(int phase=0;phase<8;++phase){
  c.lookaheadMs=1;c.releaseMs=100;c.channelLink=1;
  LookaheadLimiter limiter(fs,c);TruePeakInterpolator detector;
  double raw=0;std::array<double,4> period{};
  for(int n=0;n<8192;++n){
   l=std::sin(.5*pi*(n%4)+pi*phase/16);r=-.25*l;
   const auto reading=detector.push(l);
   if(n>=32)raw=std::max(raw,reading.peak);
   limiter.process(l,r);
   if(n>=8184&&n<8188)period[static_cast<std::size_t>(n%4)]=l;
   if(n>=8188)CHECK(std::abs(period[static_cast<std::size_t>(n%4)]-l)<1e-12);
  }
  // At quarter rate, 8x interpolation samples each tested phase.
  const double gridPeak=1.;
  CHECK(std::abs(raw-gridPeak)<.002);
  const double dc=(period[0]+period[1]+period[2]+period[3])*.25;
  const double nyquist=(period[0]-period[1]+period[2]-period[3])*.25;
  double reconstructed=0;
  for(int i=0;i<4096;++i){
   const double w=2*pi*i/4096;
   const double sample=dc+.5*((period[0]-period[2])*std::cos(w)+(period[1]-period[3])*std::sin(w))+nyquist*std::cos(2*w);
   reconstructed=std::max(reconstructed,std::abs(sample));
  }
  CHECK(reconstructed>0&&reconstructed<=ceiling+1e-12);
 }
 c.enabled=false;SamplePeakLimiter off(48000,c);l=2;r=-2;off.process(l,r);CHECK(l==2&&r==-2&&off.latency()==0);return EXIT_SUCCESS;}

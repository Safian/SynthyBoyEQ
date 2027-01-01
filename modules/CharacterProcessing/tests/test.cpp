#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#include <string_view>
#include <complex>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <CharacterProcessing/CharacterProcessing.h>
using namespace synthyboy::dsp;
static void measureCharacter(){
 constexpr double pi=3.14159265358979323846;
 constexpr int settling=480, count=2400;
 const auto powerDb=[](double ratio){return 10*std::log10(std::max(ratio,1e-30));};
 for(auto mode:{CharacterMode::Clean,CharacterMode::Subtle,CharacterMode::Warm})
  for(unsigned ratio:{1u,2u,4u})for(double tone:{1000.,7000.,11000.})for(double level:{.1,.5,.9}){
   CharacterProcessing processor;
   processor.configure(mode,ratio);
   const double fold=std::min(3*tone,48000.-3*tone);
   double energy=0;
   std::complex<double> fundamental{},third{};
   for(int n=0;n<settling+count;++n){
    const double y=processor.process(level*std::sin(2*pi*tone*n/48000.));
    if(n<settling)continue;
    energy+=y*y;
    fundamental+=y*std::polar(1.,-2*pi*tone*n/48000.);
    third+=y*std::polar(1.,-2*pi*fold*n/48000.);
   }
   const double total=energy/count,signal=2*std::norm(fundamental)/(count*count);
   const double thirdPower=2*std::norm(third)/(count*count);
   std::cout<<static_cast<int>(mode)<<','<<ratio<<','<<tone<<','<<level<<','
            <<powerDb(total/(.5*level*level))<<','<<powerDb(std::max(0.,total-signal)/signal)
            <<','<<powerDb(thirdPower/signal)<<'\n';
  }
}
// The largest step above the steps of both steady modes at 0.9 peak; negative on a failure.
static double measureTransitions(bool print){
 constexpr double pi=3.14159265358979323846;
 constexpr int period=48, warmup=480, tail=1200;
 constexpr double tolerance=1e-8;
 double worst=0;
 if(print)std::cout<<"from,to,ratio,peak_input,latency_samples,rms_delta_db,"
            "peak_step,peak_excess_step,settled_after_samples\n";
 for(auto from:{CharacterMode::Subtle,CharacterMode::Warm}){
  const auto to=from==CharacterMode::Subtle?CharacterMode::Warm:CharacterMode::Subtle;
  for(unsigned ratio:{1u,2u,4u})for(double level:{.1,.9}){
   double worstStep=0,worstExcess=0,fromEnergy=0,toEnergy=0;
   int settledAfter=0;
   std::size_t latency=0;
   for(int phase=0;phase<period;++phase){
    CharacterProcessing live,original,destination;
    if(!live.configure(from,ratio)||!original.configure(from,ratio)||!destination.configure(to,ratio))
     return -1;
    latency=live.latency();
    double previousLive=0,previousOriginal=0,previousDestination=0;
    for(int n=-warmup;n<tail;++n){
     const double input=level*std::sin(2*pi*(n+phase)/period);
     if(n==0&&(!live.setModeSameLatency(to)||live.latency()!=latency))
      return -1;
     const double switched=live.process(input),oldMode=original.process(input),
                  newMode=destination.process(input);
     if(!std::isfinite(switched)||(n<0&&switched!=oldMode))
      return -1;
     if(n>=0){
      const auto step=std::abs(switched-previousLive);
      const auto steadyStep=std::max(std::abs(oldMode-previousOriginal),
                                     std::abs(newMode-previousDestination));
      worstStep=std::max(worstStep,step);
      worstExcess=std::max(worstExcess,step-steadyStep);
      if(std::abs(switched-newMode)>tolerance)
       settledAfter=std::max(settledAfter,n+1);
      if(phase==0&&n>=tail-period){
       fromEnergy+=oldMode*oldMode;
       toEnergy+=newMode*newMode;
      }
     }
     previousLive=switched;
     previousOriginal=oldMode;
     previousDestination=newMode;
    }
   }
   if(settledAfter==tail)return -1;
   worst=std::max(worst,worstExcess);
   const auto name=[](CharacterMode mode){return mode==CharacterMode::Subtle?"Subtle":"Warm";};
   if(print)std::cout<<name(from)<<','<<name(to)<<','<<ratio<<','<<level<<','<<latency<<','
            <<10*std::log10(toEnergy/fromEnergy)<<','<<worstStep<<','<<worstExcess<<','
            <<settledAfter<<'\n';
  }
 }
 return worst;
}
int main(int argc,char** argv){
 if(argc==2&&std::string_view(argv[1])=="--measure"){measureCharacter();return EXIT_SUCCESS;}
 if(argc==2&&std::string_view(argv[1])=="--measure-transitions")
  return measureTransitions(true)>=0?EXIT_SUCCESS:EXIT_FAILURE;
CharacterProcessing c;CHECK(c.configure(CharacterMode::Clean,4));CHECK(c.latency()==0);CHECK(c.process(.7)==.7);CHECK(c.configure(CharacterMode::Warm,2));CHECK(c.latency()==47);double y=0;for(int i=0;i<200;++i)y=c.process(.8);CHECK(std::abs(y-CharacterProcessing::shape(.8,CharacterMode::Warm))<1e-5);CHECK(CharacterProcessing::shape(.8,CharacterMode::Warm)<CharacterProcessing::shape(.8,CharacterMode::Subtle));CHECK(std::abs(CharacterProcessing::shape(-.8,CharacterMode::Warm)+CharacterProcessing::shape(.8,CharacterMode::Warm))<1e-12);CHECK(!c.configure(CharacterMode::Warm,3));
for(const auto mode:{CharacterMode::Subtle,CharacterMode::Warm}){
 const double drive=mode==CharacterMode::Subtle?.35:1.2;
 for(unsigned ratio:{1u,2u,4u}){
  CHECK(c.configure(mode,ratio));
  for(double input:{-4.,-1.,-.01,0.,.01,1.,4.}){
   c.reset();
   for(int i=0;i<128;++i)y=c.process(input);
   const double exponential=std::expm1(2*drive*input);
   CHECK(std::abs(y-exponential/((exponential+2)*drive))<1e-5);
  }
 }
}
// Coherent projection: Warm's 33 kHz third harmonic folds to 15 kHz at 48 kHz.
const auto component=[](unsigned ratio,double hz){
 CharacterProcessing processor;
 processor.configure(CharacterMode::Warm,ratio);
 constexpr double pi=3.14159265358979323846;
 double real=0,imaginary=0;
 for(int i=0;i<2880;++i){
  const double out=processor.process(.9*std::sin(2*pi*11000*i/48000.));
  if(i>=480){
   const double angle=2*pi*hz*i/48000.;
   real+=out*std::cos(angle);imaginary+=out*std::sin(angle);
  }
 }
 return 2*std::hypot(real,imaginary)/2400;
};
const double alias=component(1,15000),fundamental=component(1,11000);
CHECK(alias>.01);
for(unsigned ratio:{2u,4u}){
 CHECK(component(ratio,15000)<.1*alias);
 CHECK(std::abs(component(ratio,11000)/fundamental-1)<.01);
}
CHECK(c.configure(CharacterMode::Subtle,4));
CHECK(!c.setModeSameLatency(CharacterMode::Clean));
CharacterProcessing reference;
CHECK(reference.configure(CharacterMode::Subtle,4));
for(int i=0;i<80;++i)CHECK(c.process(.3)==reference.process(.3));
CHECK(c.setModeSameLatency(CharacterMode::Warm));
// The output sample at the switch still includes the existing decimator history.
CHECK(c.process(.3)>.25);
// The change is a fade of the drive: no step beyond those of the steady modes (a hard switch had 0.21), and a change back in the middle starts from there.
const double excess=measureTransitions(false);
CHECK(excess>=0&&excess<1e-3);
for(int i=0;i<CharacterProcessing::fadeLength/2;++i)c.process(.3);
const float middle=c.drive();CHECK(middle>.6f&&middle<.95f);
CHECK(c.setModeSameLatency(CharacterMode::Subtle)&&c.drive()==middle);
for(unsigned i=0;i<CharacterProcessing::fadeLength;++i)c.process(.3);
CHECK(c.drive()==CharacterProcessing::driveOf(CharacterMode::Subtle));
// Targets: third harmonic of 1 kHz at most 1 % in Subtle at full scale; in Warm 3 % between -6 and -5 dBFS peak.
const auto third=[](CharacterMode mode,double level){
 CharacterProcessing p;p.configure(mode,2);constexpr double pi=3.14159265358979323846;std::complex<double> h1{},h3{};
 for(int n=0;n<1440;++n){const double y=p.process(level*std::sin(2*pi*n/48.));if(n>=480){h1+=y*std::polar(1.,-2*pi*n/48.);h3+=y*std::polar(1.,-2*pi*n/16.);}}
 return std::abs(h3)/std::abs(h1);
};
CHECK(third(CharacterMode::Subtle,1.)<.01);
CHECK(third(CharacterMode::Warm,std::pow(10.,-6/20.))<.03&&third(CharacterMode::Warm,std::pow(10.,-5/20.))>.03);
return EXIT_SUCCESS;
}

#include <StereoAnalyzer/StereoAnalyzer.h>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
using namespace synthyboy::dsp;

int main(int argc, char** argv) {
 constexpr int N=2048;
 StereoAnalyzer a(N);
 std::vector<float> l(N),r(N);
 std::vector<StereoBin> b(a.bins());
 auto analyze=[&](double dt=0,double tau=0){return a.analyze(l.data(),r.data(),N,b.data(),b.size(),dt,tau);};
 for(int i=0;i<N;++i) l[i]=r[i]=.5f*std::sin(2*spectrumPi*23*i/N);
 CHECK(analyze());
 CHECK(b[23].energyValid&&b[23].sideFraction<1e-12&&b[23].correlationValid&&std::abs(b[23].correlation-1)<1e-12);
 CHECK(a.frame().correlation&&std::abs(*a.frame().correlation-1)<1e-12);
 CHECK(std::abs(a.frame().midRms-.5/std::sqrt(2.))<1e-8);
 for(int i=0;i<N;++i)r[i]=-l[i];
 CHECK(analyze(80*std::log(2.),80));
 CHECK(std::abs(b[23].sideFraction-.5)<1e-12&&std::abs(b[23].correlation)<1e-12);
 CHECK(a.frame().sideFraction&&*a.frame().sideFraction==1); // unaveraged
 a.reset();
 CHECK(analyze(0,80));
 CHECK(std::abs(b[23].sideFraction-1)<1e-12&&std::abs(b[23].correlation+1)<1e-12);
 std::fill(r.begin(),r.end(),0);
 CHECK(analyze());
 CHECK(std::abs(b[23].sideFraction-.5)<1e-12&&!b[23].correlationValid&&!a.frame().correlation);
 std::fill(l.begin(),l.end(),0);
 CHECK(analyze()&&!b[23].energyValid&&!b[23].correlationValid&&!a.frame().sideFraction);

 // Independent frame and bin references: direct DFT of time-domain M/S.
 double maxPowerError=0,maxLevelError=0,maxDbError=0;
 std::mt19937 noise(731);
 for(int bin:{1,23,127,900,1023,0}) {
  for(int i=0;i<N;++i) {
   const double angle=2*std::acos(-1.)*i*bin/N;
   l[i]=bin?.75*std::sin(angle):double(noise())/4294967296.-.5;
   r[i]=bin?.25*std::cos(angle):double(noise())/4294967296.-.5;
  }
  CHECK(analyze());
  double m2=0,s2=0;
  for(int i=0;i<N;++i) {
   const double mid=(double(l[i])+r[i])/2,side=(double(l[i])-r[i])/2;
   m2+=mid*mid;s2+=side*side;
  }
  maxLevelError=std::max({maxLevelError,std::abs(a.frame().midRms-std::sqrt(m2/N)),
                          std::abs(a.frame().sideRms-std::sqrt(s2/N))});
  CHECK(a.frame().correlation&&std::abs(*a.frame().correlation)<(bin?1e-7:.08));
  for(int k:{0,1,bin,23,127,900,1023,N/2}) {
   std::complex<double> m{},s{};
   for(int i=0;i<N;++i) {
    const double theta=std::acos(-1.)*i/N;
    const auto weight=std::polar(std::pow(std::sin(theta),2),-2*theta*k);
    m+=(double(l[i])+r[i])*.5*weight;
    s+=(double(l[i])-r[i])*.5*weight;
   }
   const double scale=(k==0||k==N/2?1.:2.)/(N*N*3./8);
   maxPowerError=std::max({maxPowerError,std::abs(b[k].midPower-std::norm(m)*scale),
                           std::abs(b[k].sidePower-std::norm(s)*scale)});
   // The adapter publishes both power traces as dB for the Stereo Frequency display.
   for(auto pair:{std::pair<double,double>{b[k].midPower,std::norm(m)*scale},
                  std::pair<double,double>{b[k].sidePower,std::norm(s)*scale}})
    if(pair.second>1e-10)
     maxDbError=std::max(maxDbError,std::abs(powerToDb(pair.first)-10*std::log(pair.second)/std::log(10.)));
   if(k==bin&&bin>0)CHECK(b[k].correlationValid&&std::abs(b[k].correlation)<1e-7);
  }
 }
 CHECK(maxPowerError<1e-12&&maxLevelError<1e-12&&maxDbError<1e-6);
 if(argc==2&&std::string(argv[1])=="--bench") {
  using Clock=std::chrono::steady_clock;
  double checksum=0;
  std::cout<<"maxPowerError "<<maxPowerError<<" maxLevelError "<<maxLevelError<<" maxDbError "<<maxDbError<<"\n";
  for(int i=-64;i<200;++i) {
   const auto start=Clock::now();
   CHECK(analyze(512000./48000.,80));
   const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
   checksum+=b[(i+64)%b.size()].sidePower;
   if(i>=0)std::cout<<elapsed<<" ";
  }
  std::cout<<"\nchecksum "<<checksum<<"\n";
 }
 return EXIT_SUCCESS;
}

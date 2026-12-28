#include <chrono>
#include <vector>
#include <limits>
#include <algorithm>
using Clock=std::chrono::steady_clock;
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <PhaseCorrelation/PhaseCorrelation.h>
using namespace synthyboy::dsp;
int main(int argc,char** argv){
float a[]={1,-1,1,-1},b[]={-1,1,-1,1},c[]={1,1,-1,-1},z[]={0,0,0,0};CHECK(std::abs(*phaseCorrelation(a,a,4)-1)<1e-12);CHECK(std::abs(*phaseCorrelation(a,b,4)+1)<1e-12);CHECK(*phaseCorrelation(a,c,4)==0);CHECK(!phaseCorrelation(a,z,4));

 std::vector<float> l(2048),r(2048);
 double worst=0;
 for(unsigned n:{64u,128u,512u,2048u})for(int degrees=-180;degrees<=180;degrees+=15){
  const double phi=degrees*std::acos(-1.)/180;
  for(unsigned i=0;i<n;++i){
   const double t=6*std::acos(-1.)*i/n;
   l[i]=.75*std::sin(t);
   r[i]=.01*std::sin(t+phi);
  }
  auto corr=phaseCorrelation(l.data(),r.data(),n);
  CHECK(corr&&std::abs(*corr)<=1);
  worst=std::max(worst,std::abs(*corr-std::cos(phi)));
 }
 CHECK(worst<1e-7);
 CHECK(!phaseCorrelation(nullptr,r.data(),32)&&!phaseCorrelation(l.data(),r.data(),0));
 const float invalid[]={std::numeric_limits<float>::infinity()};
 CHECK(!phaseCorrelation(invalid,a,1));
 for(double fs:{44100.,96000.})for(unsigned block:{32u,128u,1000u}){   // 50 Hz with 60 degrees between the channels reads +0.5 all the time
  CorrelationMeter meter;double low=1,high=-1;
  std::vector<float> x(block),y(block);
  const unsigned blocks=unsigned(3*fs/block);
  for(unsigned b=0;b<blocks;++b){
   for(unsigned i=0;i<block;++i){const double t=2*std::acos(-1.)*50*(double(b)*block+i)/fs;x[i]=float(.5*std::sin(t));y[i]=float(.5*std::sin(t+std::acos(-1.)/3));}
   CHECK(meter.push(x.data(),y.data(),block,fs));
   if(b*double(block)>2*fs){low=std::min(low,meter.correlation());high=std::max(high,meter.correlation());}
  }
  CHECK(low>.48&&high<.52&&std::abs(meter.sideFraction()-.25)<.02);
  std::fill(x.begin(),x.end(),0.f);
  for(unsigned b=0;b<unsigned(1.1*fs/block)+1;++b)meter.push(x.data(),x.data(),block,fs);
  CHECK(!meter.valid()&&meter.correlation()==0);
 }
 if(argc==2&&std::string(argv[1])=="--bench"){
  std::cout<<worst<<'\n';
  volatile double sink=0;
  for(int j=-64;j<200;++j){
   r[0]=(j&1)?.01f:-.01f;
   const auto start=Clock::now();
   sink=*phaseCorrelation(l.data(),r.data(),l.size());
   const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
   if(j>=0)std::cout<<elapsed<<" ";
  }
  CHECK(std::isfinite(sink));
 }
 return EXIT_SUCCESS;
}

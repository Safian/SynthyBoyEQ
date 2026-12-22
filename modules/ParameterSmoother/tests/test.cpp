#include <ParameterSmoother/ParameterSmoother.h>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <algorithm>
#include <array>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
using namespace synthyboy::dsp;
int main(int argc,char**){
 ParameterSmoother s;
 s.reset(NAN);CHECK(s.next()==0.);
 for(const unsigned n:{1u,2u,3u,16u,127u,512u,4096u}){
  s.reset(-.875);
  CHECK(s.setTarget(3.,n));
  for(unsigned k=1;k<=n;++k){
   const double y=s.next();
   CHECK(std::abs(y-(-.875+3.875*k/n))<1e-12);
   if(k==n)CHECK(y==3.);
  }
  CHECK(s.next()==3.);
 }
 s.reset(0);CHECK(s.setTarget(1,16));
 for(unsigned i=0;i<5;++i)s.next();
 CHECK(!s.setTarget(NAN,3)&&!s.setTarget(INFINITY,0));
 CHECK(s.next()==.375);
 CHECK(s.setTarget(-1,4));
 for(int i=1;i<=4;++i)CHECK(s.next()==.375-1.375*i/4);
 CHECK(s.setTarget(0,0)&&s.next()==0.);
 const double max=std::numeric_limits<double>::max();
 s.reset(max);CHECK(!s.setTarget(-max,32)&&s.next()==max);
 // The Dynamic EQ changes its correction every 16 samples. Compare the
 // output of a modulated one-pole against a closed-form coefficient ramp.
 s.reset(0.);
 double state=0.,reference=0.,start=0.,exp=0.;
 const double alpha=1.-std::exp(-1./16.);
 for(int block=0;block<256;++block){
  const double end=block%2?.02:.98;
  CHECK(s.setTarget(end,16));
  for(int j=1;j<=16;++j){
   const double x=std::sin((block*16+j)*.31);
   state+=s.next()*(x-state);
   reference+=(start+(end-start)*j/16)*(x-reference);
   exp+=alpha*(end-exp);
   CHECK(std::abs(state-reference)<1e-13);
  }
  CHECK(s.next()==end&&std::abs(exp-end)>.1);
  start=end;
 }
 if(argc>1){
  std::array<double,101> times{};
  volatile double sink=0.;
  for(double& elapsed:times){
   const auto before=std::chrono::steady_clock::now();
   for(int i=0;i<2048;++i){
    double sum=0.;
    for(int j=0;j<8;++j){
     s.setTarget(((i+j)%73)*.01,16);
     for(int k=0;k<16;++k)sum+=s.next();
    }
    sink=sum;
   }
   elapsed=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-before).count()/2048;
  }
  for(double t:times)std::cout<<t<<"\n";
  CHECK(std::isfinite(sink));
 }
}

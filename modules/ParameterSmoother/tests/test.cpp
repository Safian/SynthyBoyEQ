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
   CHECK(std::abs(y-(-.875+3.875*fadeShape(double(k)/n)))<1e-12);
   if(k==n)CHECK(y==3.);
  }
  CHECK(s.next()==3.);
 }
 // A target on the way waits for the end of the move and the newest one wins; the value never turns round with a corner.
 s.reset(0);CHECK(s.setTarget(1,16));
 for(int i=1;i<=5;++i)CHECK(s.next()==fadeShape(i/16.));
 CHECK(!s.setTarget(NAN,3)&&!s.setTarget(INFINITY,0));
 CHECK(s.setTarget(5,9)&&s.setTarget(-1,4));
 for(int i=6;i<=16;++i)CHECK(s.next()==fadeShape(i/16.));
 for(int i=1;i<=4;++i)CHECK(std::abs(s.next()-(1-2*fadeShape(i/4.)))<1e-15);
 CHECK(s.next()==-1.);
 // Back to the running target: nothing waits any more.
 CHECK(s.setTarget(1,8));s.next();CHECK(s.setTarget(3,8)&&s.setTarget(1,8));for(int i=0;i<30;++i)s.next();CHECK(s.next()==1.);
 CHECK(s.setTarget(0,8));s.next();CHECK(s.setTarget(0,0)&&s.next()==0.&&s.next()==0.);
 const double max=std::numeric_limits<double>::max();
 s.reset(max);CHECK(!s.setTarget(-max,32)&&s.next()==max);
 // New targets faster than the moves: slope and bend stay those of the shape.
 s.reset(0);double y1=0,y2=0,bend=0;
 for(int i=0;i<20000;++i){if(i%128==0)CHECK(s.setTarget(i%256?1:-1,221));const double y=s.next();bend=std::max(bend,std::abs(y-2*y1+y2));y2=y1;y1=y;}
 CHECK(bend<2*5.8/(221.*221.));
 if(argc>1){
  std::array<double,101> times{};
  volatile double sink=0.;
  for(double& elapsed:times){
   const auto before=std::chrono::steady_clock::now();
   for(int i=0;i<2048;++i){
    double sum=0.;
    for(int j=0;j<8;++j){
     s.setTarget(((i+j)%73)*.01+.001*(i%2),16);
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

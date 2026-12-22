#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <DynamicsGainComputer/DynamicsGainComputer.h>
using namespace synthyboy::dsp;
int main(){
CHECK(*dynamicGainDb(-10,-20,2,0,20,DynamicsMode::CompressAbove)==-5);CHECK(*dynamicGainDb(-30,-20,2,0,3,DynamicsMode::ExpandBelow)==-3);CHECK(*dynamicGainDb(-20,-20,2,4,20,DynamicsMode::CompressAbove)==-.25);CHECK(*dynamicGainDb(-10,-20,1,0,20,DynamicsMode::CompressAbove)==0);CHECK(!dynamicGainDb(0,0,.5,0,0,DynamicsMode::CompressAbove));
CHECK(*signedDynamicGainDb(-10,-20,2,0,3,DynamicsMode::CompressAbove)==3);CHECK(*signedDynamicGainDb(-10,-20,2,0,-3,DynamicsMode::CompressAbove)==-3);CHECK(*signedDynamicGainDb(-30,-20,2,0,4,DynamicsMode::ExpandBelow)==4);
 // Independent reference: average the two straight transfer lines over
 // uniformly shifted thresholds. A midpoint grid split at the crossing
 // integrates each linear segment exactly.
 for(auto mode:{DynamicsMode::CompressAbove,DynamicsMode::ExpandBelow})
 for(double threshold:{-120.,-24.,24.})
 for(double ratio:{1.,1.5,2.,10.,100.})
 for(double knee:{0.,0.125,6.,48.})
 for(double range:{-30.,-1.,0.,1.,30.}){
  auto gain=[&](double offset){
   return signedDynamicGainDb(threshold+offset,threshold,ratio,knee,range,mode);
  };
  for(int i=-128;i<=128;++i){
   const double offset=i*.5;
   const double oriented=mode==DynamicsMode::CompressAbove?offset:-offset;
   const double start=-knee*.5, stop=std::min(oriented,knee*.5);
   const double active=knee==0?1.:std::max(0.,stop-start)/knee;
   const double input=std::max(0.,oriented-(start+stop)*.5);
   const double output=mode==DynamicsMode::CompressAbove?input/ratio:input*ratio;
   const double expected=std::copysign(std::min(std::abs(range),active*std::abs(output-input)),range);
   auto actual=gain(offset);
   CHECK(actual&&std::abs(*actual-expected)<1e-11);
  }
  for(double edge:{-knee*.5,knee*.5}){
   auto l=gain(edge-1e-8), m=gain(edge), r=gain(edge+1e-8);
   CHECK(l&&m&&r&&std::abs(*m-*l)<1.01e-6&&std::abs(*r-*m)<1.01e-6);
  }
 }
 CHECK(!signedDynamicGainDb(0.,0.,2.,-1.,6.,DynamicsMode::CompressAbove));
 CHECK(!signedDynamicGainDb(0.,0.,2.,1.,NAN,DynamicsMode::ExpandBelow));
return EXIT_SUCCESS;
}

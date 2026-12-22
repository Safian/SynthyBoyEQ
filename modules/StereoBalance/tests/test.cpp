#include <StereoBalance/StereoBalance.h>
#include <cstdlib>
#include <iostream>
#include <limits>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)

int main(){
 using namespace synthyboy::dsp;
 for(double b:{std::nextafter(-1.,-2.),std::nextafter(1.,2.),
               std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()})
  CHECK(!stereoBalance(b));
 for(int direction:{-1,1}){
  BalanceGains previous{};
  constexpr int steps=4096;
  for(int i=-steps;i<=steps;++i){
   const double b=direction*i/double(steps);
   auto gains=stereoBalance(b);
   CHECK(gains);
   auto [l,r]=*gains;
   // Direct interpolation between the three endpoint gain pairs.
   CHECK(l==(b<0?1.:1.-b)&&r==(b>0?1.:1.+b));
   CHECK(l*l+r*r==1.+(1.-std::abs(b))*(1.-std::abs(b)));
   if(i>-steps){
    CHECK(std::abs(previous.left-l)+std::abs(previous.right-r)==1./steps);
    CHECK(direction*(previous.left-l)>=0&&direction*(r-previous.right)>=0);
   }
   previous=*gains;
  }
 }
 return EXIT_SUCCESS;
}

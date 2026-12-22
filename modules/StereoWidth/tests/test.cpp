#include <StereoWidth/StereoWidth.h>
#include <cmath>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)

int main(){
 using namespace synthyboy::dsp;
 using namespace width_parameters;
 static_assert(widthMin==0 && widthDefault==100 && widthMax==200);
 static_assert(midGainMin==-30 && midGainMax==30 && sideGainMin==-30 && sideGainMax==30);
 // Direct L/R crossfeed matrix, independent of the M/S helper.
 for(int i=0;i<64;++i){
  const double a=std::sin(.73*i);
  for(double b:{a,-a,std::cos(1.17*i),0.}){
   for(int width=0;width<=200;++width){
    auto unity=stereoWidth(a,b,width);
    CHECK(std::abs(unity.left+unity.right-a-b)<1e-14);
    if(width==100)CHECK(std::abs(unity.left-a)<1e-15&&std::abs(unity.right-b)<1e-15);
    if(width==0)CHECK(unity.left==unity.right);
    for(double m:{midGainMin,midGainDefault,midGainMax})
     for(double s:{sideGainMin,sideGainDefault,sideGainMax}){
      double gm=std::pow(10.,m/20.),gs=std::pow(10.,s/20.);
      double direct=(gm+gs*width/100.)/2,cross=gm-direct;
      auto x=stereoTransform(a,b,width,gm,gs);
      CHECK(std::abs(x.left-(direct*a+cross*b))<1e-12);
      CHECK(std::abs(x.right-(cross*a+direct*b))<1e-12);
      CHECK(std::abs(x.left+x.right-gm*(a+b))<1e-12);
     }
   }
  }
 }
 return EXIT_SUCCESS;
}

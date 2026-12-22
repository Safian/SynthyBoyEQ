#include <StereoProcessing/StereoProcessing.h>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)

int main(){
 using namespace synthyboy::dsp;
 // Projection matrices P in L/R coordinates. Full path = I-P + H P.
 struct Route {Placement p;double a,b,d;};
 for(Route route: {Route{Placement::Stereo,1,0,1}, {Placement::Left,1,0,0},
                   {Placement::Right,0,0,1}, {Placement::Mid,.5,.5,.5}, {Placement::Side,.5,-.5,.5}}){
  RoutedBiquad full,selected;
  const BiquadCoefficients filt{.5,.25,0,-.25,0};
  CHECK(full.configure(filt,route.p)&&selected.configure(filt,route.p));
  for(int pass=0;pass<2;++pass){
   full.reset();selected.reset();
   double prevL=0,prevR=0,yl=0,yr=0;
   for(int i=0;i<1024;++i){
    const double l=std::cos(i*.1),r=i<128?l:std::sin(i*.731);
    const auto ms=midSide(l,r);
    CHECK(std::abs(ms.mid+ms.side-l)<1e-14&&std::abs(ms.mid-ms.side-r)<1e-14);
    const double pl=route.a*l+route.b*r,pr=route.b*l+route.d*r;
    yl=.5*pl+.25*(prevL+yl);yr=.5*pr+.25*(prevR+yr);
    prevL=pl;prevR=pr;
    double a=l,b=r;
    selected.processSelected(a,b);
    CHECK(std::abs(a-yl)<1e-13&&std::abs(b-yr)<1e-13);
    a=l;b=r;full.process(a,b);
    CHECK(std::abs(a-(l-pl+yl))<1e-13&&std::abs(b-(r-pr+yr))<1e-13);
    if(route.p==Placement::Side)CHECK(std::abs(a+b-l-r)<1e-13);
   }
  }
 }
 return EXIT_SUCCESS;
}

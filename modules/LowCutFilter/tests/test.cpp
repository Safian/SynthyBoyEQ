#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <LowCutFilter/LowCutFilter.h>
using namespace synthyboy::dsp;
int main(){
auto k=lowCut(48000,1000,.707);CHECK(k);CHECK(std::abs(k->response(0))<1e-10 && std::abs(std::abs(k->response(pi)) -1)<1e-10); CHECK(!lowCut(48000,24000,1));CHECK(!lowCut(48000,1000,0));
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){auto v=lowCut(fs,f,q);CHECK(v); Biquad b;CHECK(b.configure(*v));for(int i=0;i<1000;++i)CHECK(std::isfinite(b.process(i==0?1:0)));}

 double worst=0,margin=1;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,15.,20.,40.,80.,160.})for(int order=1;order<=16;order++){
  for(double r:{.1,.5,1.,2.,10.}){
   const double w=2*std::atan(r*std::tan(pi*f/fs));
   double magnitude=1;
   if(order%2){
    auto first=firstOrderLowCut(fs,f); CHECK(first && std::abs(first->a1)<1);
    magnitude=std::abs(first->response(w));
   }
   for(int i=0;i<order/2;i++){
    const auto h=lowCut(fs,f,.5/std::cos((2*i+1+order%2)*pi/(2*order))); CHECK(h);
    CHECK(h->a1*h->a1<4*h->a2);
    margin=std::min(margin,1-std::sqrt(h->a2));
    magnitude*=std::abs(h->response(w));
   }
   const double expected=1/std::hypot(1.,std::pow(r,-order));
   const double error=std::abs(magnitude/expected-1);
   CHECK(error<1e-5); worst=std::max(worst,error);
  }
 }
 CHECK(margin>3e-5);
 std::cout<<"relative magnitude error "<<worst<<" pole margin "<<margin<<'\n';
return EXIT_SUCCESS;
}

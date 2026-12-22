#include <cstdlib>
#include <limits>
#include <algorithm>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <Biquad/Biquad.h>
using namespace synthyboy::dsp;
int main(){
Biquad b; CHECK(b.process(.25)==.25); CHECK(!b.configure({1,0,0,2,1})); CHECK(b.configure({.5,0,0,-.5,0})); double expected=.5;for(int i=0;i<60;++i){CHECK(std::abs(b.process(i==0?1:0)-expected)<1e-14);expected*=.5;} CHECK(b.process(INFINITY)==0);CHECK(b.process(0)==0); CHECK(!normalize(1,0,0,0,0,0));
BiquadCoefficients c{.1,.2,.1,-.7,.2};CHECK(b.configure(c));
 double x1=0,x2=0,y1=0,y2=0;
 for(int i=0;i<10000;++i){double x=std::sin(.037*i)+.1*std::cos(.83*i);double y=c.b0*x+c.b1*x1+c.b2*x2-c.a1*y1-c.a2*y2;CHECK(std::abs(b.process(x)-y)<1e-12);x2=x1;x1=x;y2=y1;y1=y;}

 CHECK(!normalize(1,0,0,1,-1,0) && !normalize(1,0,0,1,1,0));
 CHECK(b.configure({0,1,0,0,0}));
 CHECK(b.process(std::numeric_limits<double>::denorm_min())==0 && b.process(0)==0);
 CHECK(b.process(1e-299)==0 && b.process(0)==1e-299);
 double worst=0,margin=1;
 for(double f:{10.,1000.,23520.})for(double q:{.1,.707,2.,20.}){
  const double w=2*pi*f/48000,alpha=std::sin(w)/(2*q);
  auto coeff=normalize(alpha,0,-alpha,1+alpha,-2*std::cos(w),1-alpha);
  CHECK(coeff && b.configure(*coeff));
  auto root=std::sqrt(std::complex<double>(coeff->a1*coeff->a1-4*coeff->a2,0));
  for(double sign:{-1.,1.})margin=std::min(margin,1-std::abs((-coeff->a1+sign*root)/2.));
  const double g=std::tan(w/2),k=1/q;
  double s1=0,s2=0,v1=0,v2=0;
  for(int n=0;n<8192;n++){
   const double x=n==0?1.:n<4096?.5*std::sin(.1*n):0.;
   const double y=b.process(x);
   const double v=x-coeff->a1*v1-coeff->a2*v2;
   const double direct=coeff->b0*v+coeff->b2*v2;
   v2=v1; v1=v;
   const double band=(s1+g*(x-s2))/(1+g*(g+k)),low=s2+g*band;
   s1=2*band-s1;s2=2*low-s2;
   CHECK(std::abs(y-direct)<1e-9 && std::abs(y-k*band)<1e-9);
   worst=std::max({worst,std::abs(y-direct),std::abs(y-k*band)});
  }
 }
 CHECK(margin>3e-5);
 std::cout<<"peak "<<worst<<" margin "<<margin<<'\n';
 return EXIT_SUCCESS;
}

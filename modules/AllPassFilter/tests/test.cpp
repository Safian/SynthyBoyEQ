#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <AllPassFilter/AllPassFilter.h>
using namespace synthyboy::dsp;
int main(){
auto k=allPass(48000,1000,.707);CHECK(k);CHECK(std::abs(std::abs(k->response(.3))-1)<1e-10); CHECK(!allPass(48000,24000,1));CHECK(!allPass(48000,1000,0));
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){auto v=allPass(fs,f,q);CHECK(v); Biquad b;CHECK(b.configure(*v));for(int i=0;i<1000;++i)CHECK(std::isfinite(b.process(i==0?1:0)));}

 double maxError=0,minMargin=1;
 for(double fs:{44100.,48000.,96000.,192000.})for(double f:{10.,100.,1000.,fs*.49})for(double q:{.1,.707,2.,20.}){
  auto h=allPass(fs,f,q); CHECK(h);
  const auto root=std::sqrt(std::complex<double>(h->a1*h->a1-4*h->a2,0));
  for(double sign:{-1.,1.})minMargin=std::min(minMargin,1-std::abs((-h->a1+sign*root)/2.));
  const double w=2*pi*f/fs,delta=std::sin(w)*1e-4/std::max(q,1.);
  for(double x:{0.,w/2,w,pi/2,(w+pi)/2,pi})CHECK(std::abs(std::abs(h->response(x))-1)<1e-7);
  // Center delay from differentiating the prewarped analog all-pass phase.
  const double delay=-std::arg(h->response(w+delta)/h->response(w-delta))/(2*delta);
  const double error=std::abs(delay*std::sin(w)/(4*q)-1);
  CHECK(error<3e-4);
  maxError=std::max(maxError,error);
 }
 CHECK(minMargin>7e-6);
 std::cout<<"delay relative error "<<maxError<<" pole margin "<<minMargin<<'\n';
return EXIT_SUCCESS;
}

#include <cstdlib>
#include <iostream>
#include <cmath>
#include <chrono>
#include <string_view>
#include <algorithm>
#include <vector>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <Oversampling/Oversampling.h>
using namespace synthyboy::dsp;
// Offline convolution uses separate arrays for the high-rate input and
// intermediate streams, without the implementation's circular indexing.
template<class Transfer>
static std::vector<double> reference(unsigned ratio,const std::vector<double>& input,Transfer transfer){
 constexpr double pi=3.14159265358979323846;
 const int half=16*static_cast<int>(ratio);
 std::vector<double> h(2*half+1);
 double sum=0;
 for(int k=-half;k<=half;++k){
  const double angle=pi*k/half;
  const double window=.42+.5*std::cos(angle)+.08*std::cos(2*angle);
  h[k+half]=window*(k?std::sin(.9*pi*k/ratio)/(pi*k):.9/ratio);
  sum+=h[k+half];
 }
 for(auto& coefficient:h)coefficient/=sum;
 std::vector<double> interpolated(input.size()*ratio);
 for(std::size_t n=0;n<input.size();++n)
  for(std::size_t k=0;k<h.size()&&n*ratio+k<interpolated.size();++k)
   interpolated[n*ratio+k]+=ratio*input[n]*h[k];
 for(auto& value:interpolated)value=transfer(value);
 std::vector<double> output(input.size());
 for(std::size_t n=0;n<input.size();++n)
  for(std::size_t k=0;k<h.size()&&k<=n*ratio;++k)
   output[n]+=h[k]*interpolated[n*ratio-k];
 return output;
}
int main(int argc,char** argv){
const bool measure=argc==2&&std::string_view(argv[1])=="--measure";
for(unsigned ratio:{1u,2u,4u}){Oversampling o(ratio);auto id=[](double x)noexcept{return x;};std::size_t peak=0;double max=0;for(std::size_t i=0;i<150;++i){double y=o.process(i==0?1.:0.,id);if(std::abs(y)>max){max=std::abs(y);peak=i;}}CHECK(peak==o.latency());o.reset();double y=0;for(int i=0;i<300;++i)y=o.process(.25,id);CHECK(std::abs(y-.25)<1e-5);CHECK(!o.configure(3));}

// A cubic nonlinearity generates a third harmonic of 11 kHz at 33 kHz, which folds to 15 kHz at 48 kHz.
auto alias=[](unsigned ratio){Oversampling o(ratio);double re=0,im=0;const double pi=3.14159265358979323846;for(int i=0;i<6144;++i){double x=.9*std::sin(2*pi*11000*i/48000.);double y=o.process(x,[](double a)noexcept{return a*a*a;});if(i>=1024){re+=y*std::cos(2*pi*15000*i/48000.);im+=y*std::sin(2*pi*15000*i/48000.);}}return std::hypot(re,im);};
const double baseAlias=alias(1);
CHECK(alias(2)<baseAlias*.05);CHECK(alias(4)<baseAlias*.05);
if(measure){
 using Clock=std::chrono::steady_clock;
 constexpr unsigned samples=1024;
 std::vector<double> signal(samples);
 for(std::size_t n=0;n<signal.size();++n)signal[n]=.9*std::sin(6.283185307179586*11000*n/48000);
 volatile double output=0;
 for(unsigned ratio:{1u,2u,4u}){
  Oversampling processor(ratio);
  std::vector<double> times;
  for(unsigned batch=0;batch<144;++batch){
   const auto start=Clock::now();
   for(double input:signal)output=processor.process(input,[](double v)noexcept{return v*v*v;});
   if(batch>=16)times.push_back(std::chrono::duration<double,std::nano>(Clock::now()-start).count()/samples);
  }
  std::sort(times.begin(),times.end());
  std::cout<<ratio<<','<<20*std::log10(alias(ratio)/baseAlias)<<','
           <<(times[63]+times[64])*.5<<','<<times[126]<<','<<times.back()<<'\n';
 }
 CHECK(std::isfinite(output));
}
std::vector<double> input(240);
for(std::size_t i=5;i<190;++i)input[i]=.6*std::sin(.71*i)+.2*std::cos(1.43*i);
for(unsigned ratio:{2u,4u}){
 Oversampling oversampler(ratio);
 // The pre-nonlinearity state must be advanced for every phase, including
 // phases whose decimated output is discarded.
 const auto statefulCubic=[]{
  return [previous=0.](double value)mutable noexcept{
   const double driven=value+.18*previous;
   previous=value;
   return driven*driven*driven;
  };
 };
 const auto expected=reference(ratio,input,statefulCubic());
 for(int pass=0;pass<2;++pass){
  auto transfer=statefulCubic();
  oversampler.reset();
  unsigned calls=0;
  for(std::size_t i=0;i<input.size();++i){
   const double actual=oversampler.process(input[i],[&](double v)noexcept{++calls;return transfer(v);});
   CHECK(std::abs(actual-expected[i])<2e-5);
  }
  CHECK(calls==input.size()*ratio);
 }
}
return EXIT_SUCCESS;
}

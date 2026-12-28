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
constexpr double pi=3.14159265358979323846;
// Offline reference: full convolutions in double precision, with the complete halfband filters including their zero taps.
static std::vector<double> halfband(int taps,double beta){
 const int centre=(taps-1)/2;std::vector<double> h(static_cast<std::size_t>(taps));
 const auto bessel=[](double x){double sum=1,term=1;for(int k=1;k<60;++k){term*=(x*.5/k)*(x*.5/k);sum+=term;}return sum;};
 double side=0;
 for(int k=0;k<taps;++k){
  const int t=k-centre;const double r=double(t)/centre;
  h[std::size_t(k)]=t==0?.5:t%2==0?0:std::sin(.5*pi*t)/(pi*t)*bessel(beta*std::sqrt(1-r*r))/bessel(beta);if(t)side+=h[std::size_t(k)];
 }
 for(int k=0;k<taps;++k)if(k!=centre)h[std::size_t(k)]*=.5/side;
 return h;
}
static std::vector<double> convolve(const std::vector<double>& x,const std::vector<double>& h){
 std::vector<double> y(x.size());
 for(std::size_t n=0;n<x.size();++n)for(std::size_t k=0;k<h.size()&&k<=n;++k)y[n]+=h[k]*x[n-k];
 return y;
}
static std::vector<double> doubled(const std::vector<double>& x,const std::vector<double>& h){
 std::vector<double> y(2*x.size());for(std::size_t n=0;n<x.size();++n)y[2*n]=2*x[n];return convolve(y,h);
}
static std::vector<double> halved(const std::vector<double>& x,const std::vector<double>& h){
 const auto y=convolve(x,h);std::vector<double> out(x.size()/2);for(std::size_t n=0;n<out.size();++n)out[n]=y[2*n];return out;
}
template<class Transfer>
static std::vector<double> reference(unsigned ratio,const std::vector<double>& input,Transfer transfer){
 const auto outer=halfband(95,6.76),inner=halfband(23,8.5);
 auto high=doubled(input,outer);
 if(ratio==4)high=doubled(high,inner);
 for(auto& value:high)value=transfer(value);
 if(ratio==4){high=halved(high,inner);high.insert(high.begin(),0.);high.pop_back();}
 return halved(high,outer);
}
int main(int argc,char** argv){
const bool measure=argc==2&&std::string_view(argv[1])=="--measure";
for(unsigned ratio:{1u,2u,4u}){Oversampling o(ratio);auto id=[](double x)noexcept{return x;};std::size_t peak=0;double max=0;for(std::size_t i=0;i<150;++i){double y=o.process(i==0?1.:0.,id);if(std::abs(y)>max){max=std::abs(y);peak=i;}}CHECK(peak==o.latency());o.reset();double y=0;for(int i=0;i<300;++i)y=o.process(.25,id);CHECK(std::abs(y-.25)<1e-5);CHECK(!o.configure(3));}

// A cubic nonlinearity generates a third harmonic of 11 kHz at 33 kHz, which folds to 15 kHz at 48 kHz.
auto alias=[](unsigned ratio){Oversampling o(ratio);double re=0,im=0;const double pi=3.14159265358979323846;for(int i=0;i<5824;++i){double x=.9*std::sin(2*pi*11000*i/48000.);double y=o.process(x,[](double a)noexcept{return a*a*a;});if(i>=1024){re+=y*std::cos(2*pi*15000*i/48000.);im+=y*std::sin(2*pi*15000*i/48000.);}}return std::hypot(re,im);};
const double baseAlias=alias(1);
// 100 Hz bins over 4800 samples: the window is coherent, so the fundamental does not leak into the folded component.
CHECK(alias(2)<baseAlias*.0003);CHECK(alias(4)<baseAlias*.0003);
// Flat to 20 kHz at 44.1 kHz, and every tone that would fold below 20 kHz is rejected by 70 dB.
for(unsigned ratio:{2u,4u}){
 constexpr int settle=400,count=4410;
 const auto level=[&](double tone,double probe,bool linear){
  Oversampling o(ratio);double re=0,im=0;long high=0;
  for(int i=0;i<settle+count;++i){
   const double y=o.process(linear?std::sin(2*pi*tone*i/44100.):0.,[&](double v)noexcept{return linear?v:std::sin(2*pi*tone*high++/(44100.*ratio));});
   if(i>=settle){re+=y*std::cos(2*pi*probe*i/44100.);im+=y*std::sin(2*pi*probe*i/44100.);}
  }
  return 20*std::log10(2*std::hypot(re,im)/count);
 };
 for(double hz:{20.,1000.,10000.,18000.,19000.,20000.})CHECK(std::abs(level(hz,hz,true))<.02);
 for(double hz:{1000.,10000.,19000.,20000.})for(unsigned image=1;image<=ratio/2;++image){
  CHECK(level(image*44100.-hz,hz,false)<-70);
  if(image<ratio/2)CHECK(level(image*44100.+hz,hz,false)<-70);
 }
}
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

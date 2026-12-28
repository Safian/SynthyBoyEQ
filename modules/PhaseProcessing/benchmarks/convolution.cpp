// Cost of the partitioned convolution per 128-sample stereo block. See ../docs/benchmarks.md.
#include <PhaseProcessing/PhaseProcessing.h>
#include <cstdio>
#include <algorithm>
#include <random>
#include <time.h>
using namespace synthyboy::dsp;
static double now(){return double(clock_gettime_nsec_np(CLOCK_UPTIME_RAW))*1e-3;}
template<class F> void measure(const char* name,std::size_t taps,F&& block){
 constexpr std::size_t periods=4000,positions=4;   // 512 samples hold four 128-sample blocks
 std::mt19937 rng(1);std::uniform_real_distribution<float> u(-.5f,.5f);
 std::vector<float> in(1<<16);for(auto&v:in)v=u(rng);
 std::array<std::vector<double>,positions> t;std::vector<double> all;double sink=0;std::size_t n=0;
 for(std::size_t p=0;p<periods+64;++p)for(std::size_t k=0;k<positions;++k){
  double l[128],r[128];for(int i=0;i<128;++i){l[i]=in[(n+i)&65535];r[i]=in[(n+i+999)&65535];}n+=128;
  const double a=now();block(l,r);const double b=now();sink+=l[5]+r[7];
  if(p>=64){t[k].push_back(b-a);all.push_back(b-a);}
 }
 double mean=0,worst=0;for(auto&v:t){std::sort(v.begin(),v.end());const double m=v[v.size()/2];mean+=m/positions;worst=std::max(worst,m);}
 double raw=0;for(double v:all)raw+=v/double(all.size());std::sort(all.begin(),all.end());
 printf("%-10s %6zu taps: block position medians mean %.2f us worst %.2f us ratio %.2f | all mean %.2f p99 %.2f p99.9 %.2f max %.2f %s\n",name,taps,mean,worst,worst/mean,raw,all[all.size()*99/100],all[all.size()*999/1000],all.back(),sink==1.23?"!":"");
}
int main(){
 for(std::size_t taps:{1023u,2047u,4095u,8191u,16383u}){
  std::array<FIRKernel,4> k;std::vector<double> m(32769,1.);
  for(int p=0;p<4;++p){for(std::size_t i=0;i<3000;++i)m[i]=2+p*.1;k[p].replace(windowedImpulse({m.begin(),m.end()},taps,taps/2,true));}
  for(auto basis:{FIRBasis::LeftRight,FIRBasis::MidSide,FIRBasis::Matrix}){
   PartitionedConvolver c;c.prepare(taps);c.set({basis,{&k[0],&k[1],basis==FIRBasis::Matrix?&k[2]:nullptr,basis==FIRBasis::Matrix?&k[3]:nullptr}});
   measure(basis==FIRBasis::LeftRight?"L/R":basis==FIRBasis::MidSide?"M/S":"matrix",taps,[&](double*l,double*r){for(int i=0;i<128;++i)c.process(l[i],r[i]);});
  }
  PartitionedConvolver c;c.prepare(taps);const FIRFilter a{FIRBasis::LeftRight,{&k[0],&k[1]}},b{FIRBasis::LeftRight,{&k[2],&k[3]}};c.set(a);
  bool odd=false;   // a new filter as soon as the last exchange has ended
  measure("exchanging",taps,[&](double*l,double*r){if(!c.exchanging()){odd=!odd;c.exchange(odd?b:a,221);}for(int i=0;i<128;++i)c.process(l[i],r[i]);});
 }
 // design and transform times
 std::vector<double> m(32769,1.);for(std::size_t i=0;i<3000;++i)m[i]=2;
 double a=now();FIRKernel k;for(int i=0;i<20;++i)k.replace(windowedImpulse({m.begin(),m.end()},16383,8191,true));printf("one 16383-tap kernel %.2f ms\n",(now()-a)/20e3);
}

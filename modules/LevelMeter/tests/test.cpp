#include <cstdlib>
#include <chrono>
#include <string_view>
#include <iostream>
#include <cmath>
#include <limits>
#include <vector>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <LevelMeter/LevelMeter.h>
using namespace synthyboy::dsp;
static int measureCost(){
 using Clock=std::chrono::steady_clock;
 constexpr unsigned blocks=512,batches=128;
 volatile double result=0;
 for(unsigned size:{32u,128u,512u,1024u}){
  std::vector<float> signal(size*blocks);
  for(std::size_t n=0;n<signal.size();++n)signal[n]=.7*std::sin(.131*n);
  std::vector<double> samples;
  for(unsigned batch=0;batch<16+batches;++batch){
   const auto start=Clock::now();
   for(unsigned block=0;block<blocks;++block)result=measureLevel(signal.data()+block*size,size).rms;
   if(batch>=16)samples.push_back(std::chrono::duration<double,std::nano>(Clock::now()-start).count()/blocks);
  }
  std::sort(samples.begin(),samples.end());
  std::cout<<size<<','<<(samples[63]+samples[64])*.5<<','<<samples[126]<<','<<samples.back()<<'\n';
 }
 return std::isfinite(result)?EXIT_SUCCESS:EXIT_FAILURE;
}
int main(int argc,char** argv){
 if(argc==2&&std::string_view(argv[1])=="--measure")return measureCost();
 float x[]={1,0,-1,0};
 auto a=measureLevel(x,4);
 CHECK(a.valid&&a.clip&&a.peak==1&&std::abs(a.rms-std::sqrt(.5))<1e-12);
 CHECK(!measureLevel(nullptr,4).valid&&!measureLevel(x,0).valid);
 float z[]={0,0};
 const auto silence=measureLevel(z,2);
 CHECK(silence.valid&&!silence.clip&&silence.peak==0&&silence.rms==0);
 x[2]=std::numeric_limits<float>::quiet_NaN();
 CHECK(!measureLevel(x,4).valid);
 for(unsigned rate:{44100u,48000u,96000u}){
  std::vector<float> signal(rate/10);
  for(unsigned i=0;i<signal.size();++i) signal[i]=.5*std::cos(2*std::acos(-1.)*1000*i/rate);
  for(unsigned block:{1u,31u,128u,1024u}){
   double energy=0,peak=0;
   for(std::size_t offset=0;offset<signal.size();offset+=block){
    const auto count=std::min<std::size_t>(block,signal.size()-offset);
    const auto part=measureLevel(signal.data()+offset,count);
    CHECK(part.valid&&!part.clip);
    energy+=part.rms*part.rms*count;
    peak=std::max(peak,part.peak);
   }
   CHECK(peak==.5&&std::abs(std::sqrt(energy/signal.size())-.5/std::sqrt(2.))<1e-8);
  }
 }
 // Ballistics: a steady 50 Hz average, one over that stays, a held peak, then 15 dB per second.
 for(unsigned block:{32u,128u,1024u}){
  constexpr double fs=44100;
  LevelMeter meter;std::vector<float> signal(block);double low=9,high=0,t=0;
  const auto run=[&](double seconds,double amplitude,bool watch){
   for(double end=t+seconds;t<end;t+=block/fs){
    for(unsigned i=0;i<block;++i)signal[i]=float(amplitude*std::sin(2*std::acos(-1.)*50*(t+i/fs)));
    meter.push(signal.data(),block,fs);if(watch){low=std::min(low,meter.rms());high=std::max(high,meter.rms());}
   }
  };
  const auto db=[](double a){return 20*std::log10(a);};
  run(2,.5,false);run(1,.5,true);
  CHECK(std::abs(db(low)-db(.5/std::sqrt(2.)))<.2&&std::abs(db(high)-db(.5/std::sqrt(2.)))<.2);
  CHECK(std::abs(meter.peak()-.5)<.02&&!meter.clipped());
  float over[]={1.f};meter.push(over,1,fs);
  run(1,0,false);
  CHECK(meter.clipped()&&meter.maximum()==1&&std::abs(meter.held()-1)<1e-9&&std::abs(db(meter.peak())+15)<.6);
  run(1.5,0,false);
  CHECK(std::abs(db(meter.held())+15)<.8);
  meter.clearMaximum();
  CHECK(!meter.clipped()&&meter.maximum()==0&&meter.held()==0);
 }
 return EXIT_SUCCESS;
}

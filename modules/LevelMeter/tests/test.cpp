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
 return EXIT_SUCCESS;
}

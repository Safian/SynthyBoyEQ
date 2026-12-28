#include <EQEngine/EQEngine.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>

int main(int argc,char** argv){
 using namespace synthyboy;
 if(argc!=4&&argc!=7)return EXIT_FAILURE;
 const auto rate=std::atoi(argv[1]),bits=std::atoi(argv[2]),stimulus=std::atoi(argv[3]);
 if(rate<8000||rate>192000||stimulus<0||stimulus>4)return EXIT_FAILURE;
 auto engine=std::make_unique<plugin::EQEngine>();
 dsp::LimiterConfig config;
 config.enabled=true;config.mode=dsp::LimiterMode::TruePeak;
 config.thresholdDb=config.ceilingDb=-6;config.lookaheadMs=1;
 if(argc==7){
  config.lookaheadMs=std::atof(argv[4]);config.releaseMs=std::atof(argv[5]);config.channelLink=std::atof(argv[6]);
 }
 if(!engine->prepare(rate)||!engine->configureLimiter(config)||!engine->configureDither(bits))return EXIT_FAILURE;
 constexpr std::size_t block=128;
 std::array<float,block> left{},right{};
 std::array<float,2*block> interleaved{};
 std::uint32_t random=2026;
 // Two seconds of signal and 100 ms of silence, so that the delayed end is not cut off at full level.
 for(int start=0;start<rate*2+rate/10;start+=block){
  for(std::size_t i=0;i<block;++i){
   const auto sample=start+i;
   const double time=sample/double(rate);
   const double envelope=std::clamp(std::min(time,2.-time)*48,0.,1.);
   double value=1.1*std::sin(.5*dsp::pi*(sample%4+.5));
   if(stimulus==1)value=.9*std::sin(2*dsp::pi*317*time)+.72*std::cos(2*dsp::pi*11521*time);
   if(stimulus==2){random=random*1664525u+1013904223u;value=4*(random/4294967296.-.5);}
   if(stimulus==3)value=2*std::cos(.95*dsp::pi*sample+.37);
   if(stimulus==4){
    constexpr double offsets[]={0.,2.,-2.,1.5,-1.5,0.,0.,0.};
    value=sample%131<8?offsets[sample%131]:0.;
   }
   left[i]=static_cast<float>(envelope*value);
   right[i]=stimulus<3?-.51f*left[i]:static_cast<float>(envelope*.8*std::sin(.43*dsp::pi*sample));
  }
  if(!engine->process(left.data(),right.data(),block))return EXIT_FAILURE;
  for(std::size_t i=0;i<block;++i){interleaved[2*i]=left[i];interleaved[2*i+1]=right[i];}
  std::cout.write(reinterpret_cast<const char*>(interleaved.data()),sizeof(interleaved));
 }
 return std::cout?EXIT_SUCCESS:EXIT_FAILURE;
}

#include <EQEngine/EQEngine.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>
using namespace synthyboy;
int main(){
 constexpr std::size_t frames=256,warmup=512,blocks=2048;constexpr double fs=48000;
 std::array<float,frames> l{},r{},inputL{},inputR{};
 volatile double sink=0;
 std::cout<<"case,static_bands,dynamic_bands,spectral_fft,auto_timing,oversampling,full_output,latency_samples,frames,blocks,median_us,p99_us,max_us,over_deadline_blocks\n";
 struct Case{const char* name;unsigned bands,dynamic,fft;bool automatic;unsigned oversampling;bool full=false;};
 for(const auto c:{Case{"static24",24,0,0,false,1},Case{"dynamic24_manual",24,24,0,false,1},Case{"dynamic24_auto",24,24,0,true,1},Case{"spectral2048",24,0,2048,true,1},Case{"spectral8192",24,0,8192,true,1},Case{"combined",24,24,2048,true,4},Case{"full_chain",24,24,2048,true,4,true}}){
  auto engine=std::make_unique<plugin::EQEngine>();if(!engine->prepare(fs))return 1;
  for(unsigned i=0;i<c.bands;++i){dsp::BandConfig b;b.frequency=50*std::pow(300.,i/23.);b.gain=i%2?-3:3;b.q=1.2;if(!engine->bands().configure(i,b))return 2;}
  for(unsigned i=0;i<c.dynamic;++i){dsp::DynamicConfig d;d.enabled=true;d.frequency=50*std::pow(300.,i/23.);d.q=1.2;d.rangeDb=-6;d.thresholdDb=-35;d.autoTiming=c.automatic;if(!engine->configureDynamic(i,d))return 3;}
  plugin::AdvancedConfig a;a.spectralFFT=c.fft;a.spectral.rangeDb=-6;a.spectral.thresholdDb=-40;a.spectral.stereoLink=true;a.spectral.autoTiming=c.automatic;a.oversampling=c.oversampling;if(c.oversampling>1)a.character=dsp::CharacterMode::Warm;if(!engine->configureAdvanced(a))return 4;
  if(c.full){plugin::OutputConfig o;o.inputGainDb=1;o.outputGainDb=-1;o.width=110;o.midGainDb=1;o.sideGainDb=-1;dsp::LimiterConfig lc;lc.enabled=true;lc.thresholdDb=-3;lc.ceilingDb=-1;lc.lookaheadMs=5;lc.mode=dsp::LimiterMode::TruePeak;if(!engine->configureOutput(o)||!engine->configureLimiter(lc)||!engine->configureDither(24))return 8;}
  std::vector<double> times;times.reserve(blocks);plugin::EQTelemetry telemetry;
  for(std::size_t b=0;b<warmup+blocks;++b){
   for(std::size_t i=0;i<frames;++i){const double t=(b*frames+i)/fs,level=(b%32<4?.45:.06);inputL[i]=static_cast<float>(level*(.6*std::sin(2*dsp::pi*100*t)+.4*std::cos(2*dsp::pi*1000*t)));inputR[i]=static_cast<float>(level*(.6*std::sin(2*dsp::pi*103*t)+.4*std::cos(2*dsp::pi*1537*t)));}l=inputL;r=inputR;
   const auto start=std::chrono::steady_clock::now();const bool ok=engine->process(l.data(),r.data(),frames);const auto end=std::chrono::steady_clock::now();if(!ok)return 5;
   for(std::size_t i=0;i<frames;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))return 6;
   sink+=l[b%frames];engine->pollTelemetry(telemetry);
   if(b>=warmup)times.push_back(std::chrono::duration<double,std::micro>(end-start).count());
  }
  std::sort(times.begin(),times.end());std::cout<<c.name<<','<<c.bands<<','<<c.dynamic<<','<<c.fft<<','<<c.automatic<<','<<c.oversampling<<','<<c.full<<','<<engine->latency()<<','<<frames<<','<<blocks<<','<<times[blocks/2]<<','<<times[(blocks*99)/100]<<','<<times.back()<<','<<std::count_if(times.begin(),times.end(),[&](double us){return us>1e6*frames/fs;})<<'\n';
 }
 return std::isfinite(sink)?0:7;
}

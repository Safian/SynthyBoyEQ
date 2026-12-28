// CPU time of what the control worker does for the display: the analyzer stream, one published frame, the EQ curves.
// Usage: control-worker   One line per part: the mean in microseconds and the share of one core at the rate it runs in the plug-in.
#include <SDKAdapter/AnalyzerMailbox.h>
#include <SDKAdapter/AnalyzerModes.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <random>
using namespace synthyboy;
namespace {
constexpr double fs=44100;
struct Source {
 plugin::AnalyzerPacket packet{};
 bool pollAnalyzer(plugin::AnalyzerPacket& p){p=packet;packet.firstSample+=packet.frames;return true;}
};
double cpuUs(){timespec t{};clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec*1e6+t.tv_nsec*1e-3;}
template<class Work> void measure(const char* name,double perSecond,Work&& work){
 unsigned runs=0;const double start=cpuUs();double used=0;
 do{work(runs++);used=cpuUs()-start;}while(used<400000);
 std::printf("%-28s %9.1f us  x %5.1f /s = %5.1f %%\n",name,used/runs,perSecond,used/runs*perSecond/1e4);
}
}
int main(){
 auto scene=std::make_unique<mpc::AnalyzerScene>();
 auto frame=std::make_unique<mpc::AnalyzerFrame>();
 Source source;std::mt19937 random(1);std::uniform_real_distribution<float> level(-.3f,.3f);
 for(unsigned i=0;i<source.packet.frames;++i)source.packet.preL[i]=level(random),source.packet.preR[i]=level(random),source.packet.postL[i]=level(random),source.packet.postR[i]=level(random);
 const double packets=fs/plugin::AnalyzerPacket::frames;
 for(const unsigned size:{2048u,8192u}){
  mpc::AnalyzerSettings settings;settings.fftSize=size;
  if(!scene->configure(fs))return 1;
  scene->settings(settings);scene->drain(source,2*size/plugin::AnalyzerPacket::frames);
  if(!scene->ready())return 1;
  const std::string text=" (FFT "+std::to_string(size)+")";
  measure(("analyzer stream"+text).c_str(),packets,[&](unsigned){scene->drain(source,1);});
  measure(("frame for the overlay"+text).c_str(),30,[&](unsigned){scene->snapshotInto(*frame);});
 }
 plugin::PluginConfig config;plugin::EQTelemetry telemetry;
 for(std::size_t s=0;s<config.bands.size();++s){
  auto band=mpc::slotDefaultBand(s);band.type=dsp::FilterType::Bell;band.enabled=true;band.frequency=30*std::pow(2.,s*.4);band.gain=s%2?3:-3;config.bands[s]=band;
  dsp::DynamicConfig d;d.enabled=true;d.type=band.type;d.frequency=band.frequency;d.q=band.q;d.rangeDb=-6;config.dynamics[s]=d;
 }
 mpc::DisplayTelemetry display;const auto curves=std::make_unique<mpc::CurveCache>();
 const auto move=[&](unsigned run){for(std::size_t s=0;s<config.bands.size();++s)telemetry.dynamic[s].appliedGainDb=-3-2*std::sin(.1*run+double(s));};
 measure("EQ curves, an edit",60,[&](unsigned run){move(run);if(!display.sampleEQ(config,fs,&telemetry,nullptr,nullptr,curves.get()))std::abort();});
 for(const std::size_t s:{std::size_t(0),std::size_t(23)}){auto& b=*config.bands[s];b.type=s?dsp::FilterType::HighCut:dsp::FilterType::LowCut;b.cutSlope=48;config.dynamics[s]->enabled=false;}
 measure("the same with two cuts",60,[&](unsigned run){move(run);if(!display.sampleEQ(config,fs,&telemetry,nullptr,nullptr,curves.get()))std::abort();});
 measure("EQ curves, 24 moving gains",30,[&](unsigned run){move(run);if(!display.followDynamics(telemetry,*curves))std::abort();});
 return 0;
}

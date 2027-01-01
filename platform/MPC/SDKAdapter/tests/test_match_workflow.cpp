#include <SDKAdapter/MatchWorkflow.h>
#include <cstdlib>
int main(){
 using namespace synthyboy;
 mpc::MatchWorkflow match;if(!match.configure(48000))return 1;
 std::array<double,1025> source{},ref{};source.fill(.1);ref.fill(.2);for(std::size_t i=60;i<ref.size();++i)ref[i]=.4;   // a high shelf of 6 dB, 6 dB louder overall
 // 47 frames of 1024 samples are the first full second.
 const auto take=[&](bool reference,const double* amplitude,unsigned frames){match.capture(!reference,reference);for(unsigned i=0;i<frames;++i)match.feed(reference,amplitude,amplitude,1025,.1);match.capture(false,false);};
 take(false,source.data(),46);if(match.status()!=mpc::MatchStatus::NoSignal||match.sourceFrames())return 11;
 take(false,source.data(),47);take(true,ref.data(),47);
 if(match.sourceFrames()!=47||match.referenceFrames()!=47||!match.generate(4,.25,.5)||!match.result()||match.result()->bands.empty()||match.result()->finalRms>=match.result()->initialRms)return 2;
 plugin::PluginConfig c;c.bands[0]=dsp::BandConfig{};c.bands[0]->enabled=true;c.bands[0]->gain=7;
 if(!match.stage(c)||c.bands[0]->gain!=7||!c.bands[1]||!c.bands[1]->enabled)return 3;
 for(auto& b:c.bands){b=dsp::BandConfig{};b->enabled=true;}
 if(match.stage(c)||match.status()!=mpc::MatchStatus::NoCapacity)return 4;
 int checks=0;
 if(match.generate(4,.25,.5,[&]{return ++checks>=2;})||checks<2||match.result())return 6;
 if(!match.generate(4,.25,.5))return 7;
 // New limits drop the proposal and bound the next one; invalid limits are refused.
 dsp::MatchLimits narrow;narrow.lowHz=200;narrow.highHz=4000;narrow.maxBoostDb=narrow.maxCutDb=2;
 if(!match.limits(narrow)||match.result()||match.status()!=mpc::MatchStatus::Ready||!match.generate(4,0,1))return 12;
 for(const auto& b:match.result()->bands)if(b.frequency<200||b.frequency>4000||std::abs(b.gain)>2)return 13;
 narrow.highHz=100;if(match.limits(narrow)||match.limits().highHz!=4000||!match.limits(dsp::MatchLimits{}))return 14;
 // The same tone 12 dB louder is not an EQ curve: nothing to fit.
 match.clear();ref.fill(.1*std::pow(10.,12/20.));
 take(false,source.data(),47);take(true,ref.data(),47);
 if(match.generate(8,.25,1)&&!match.result()->bands.empty())return 8;
 const auto points=match.points();if(!points)return 9;
 for(const auto& p:*points)if(std::abs(p.referenceDb-p.sourceDb)>1e-9)return 10;
 match.clear();if(match.generate(4,0,1))return 5;
 // Analyzer packets: the source hears both channels, the reference input can be the right channel alone.
 plugin::AnalyzerPacket packet;std::uint64_t position=0;
 const auto play=[&](bool reference,float level,unsigned packets){
  match.capture(!reference,reference);
  for(unsigned n=0;n<packets;++n){
   packet.firstSample=position;
   for(unsigned i=0;i<packet.frames;++i){packet.preL[i]=0;packet.preR[i]=level*float(std::sin(2*dsp::pi*1000*double(position+i)/48000));}
   position+=packet.frames;match.consume(packet);
  }
  match.capture(false,false);
 };
 play(false,.5f,500);if(!match.sourceFrames()||match.status()!=mpc::MatchStatus::SourceReady)return 15;
 match.input(2);play(true,.25f,500);if(!match.referenceFrames()||match.status()!=mpc::MatchStatus::Ready)return 16;
 // Right only (reference) against both channels of a right-panned tone (source): 6 dB in level, 3 dB of it the channel mean; aligned away.
 const auto panned=match.points();if(!panned)return 17;
 for(const auto& p:*panned)if(p.frequency>900&&p.frequency<1100&&std::abs(p.referenceDb-p.sourceDb)>.01)return 18;
 // Below -70 dBFS nothing counts.
 play(false,.0001f,500);if(match.sourceFrames()||match.status()!=mpc::MatchStatus::NoSignal)return 19;
 match.applied(false);if(match.status()!=mpc::MatchStatus::Conflict)return 20;
 match.noCapacity();if(match.status()!=mpc::MatchStatus::NoCapacity)return 21;
 return EXIT_SUCCESS;
}

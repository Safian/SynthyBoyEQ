#include <SDKAdapter/MatchWorkflow.h>
#include <cstdlib>
int main(){
 using namespace synthyboy;
 mpc::MatchWorkflow match;if(!match.configure(48000))return 1;
 std::array<double,1025> source{},ref{};source.fill(.1);ref.fill(.2);
 match.capture(true,false);match.feed(false,source.data(),source.size());match.capture(false,true);match.feed(true,ref.data(),ref.size());match.capture(false,false);
 if(match.sourceFrames()!=1||match.referenceFrames()!=1||!match.generate(4,.25,.5)||!match.result()||match.result()->bands.empty()||match.result()->finalRms>=match.result()->initialRms)return 2;
 plugin::PluginConfig c;c.bands[0]=dsp::BandConfig{};c.bands[0]->enabled=true;c.bands[0]->gain=7;
 if(!match.stage(c)||c.bands[0]->gain!=7||!c.bands[1]||!c.bands[1]->enabled)return 3;
 for(auto& b:c.bands){b=dsp::BandConfig{};b->enabled=true;}
 if(match.stage(c)||match.status()!=mpc::MatchStatus::NoCapacity)return 4;
 int checks=0;
 if(match.generate(4,.25,.5,[&]{return ++checks>=2;})||checks<2||match.result())return 6;
 if(!match.generate(4,.25,.5))return 7;
 match.clear();if(match.generate(4,0,1))return 5;
 return EXIT_SUCCESS;
}

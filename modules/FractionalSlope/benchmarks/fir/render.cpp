#include <EQEngine/EQEngine.h>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <vector>

int main(int argc,char** argv){
 using namespace synthyboy;
 if(argc!=5)return EXIT_FAILURE;
 const auto rate=std::atoi(argv[1]),taps=std::atoi(argv[2]),mode=std::atoi(argv[3]),direction=std::atoi(argv[4]);
 if(rate<44100||rate>192000||(taps!=255&&taps!=511&&taps!=1023&&taps!=2047)
    ||mode<0||mode>2||direction<0||direction>1)return EXIT_FAILURE;
 auto engine=std::make_unique<plugin::EQEngine>();
 if(!engine->prepare(rate)||!engine->bands().setLinearDesignOnlyStopped(true))return EXIT_FAILURE;
 dsp::BandConfig cut;
 cut.type=direction==0?dsp::FilterType::HighCut:dsp::FilterType::LowCut;
 cut.frequency=4000;cut.cutSlope=mode==0?9.:mode==1?63.:0.;
 cut.brickwall=mode==2;
 plugin::AdvancedConfig config;
 config.linearPhaseTaps=static_cast<std::size_t>(taps);
 if(!engine->bands().configure(0,cut)||!engine->configureAdvanced(config)
    ||engine->latency()!=static_cast<std::size_t>((taps-1)/2))return EXIT_FAILURE;
 std::vector<float> left(2*taps),right(2*taps);
 left.front()=1.f;
 if(!engine->process(left.data(),right.data(),left.size()))return EXIT_FAILURE;
 std::cout.write(reinterpret_cast<const char*>(left.data()),left.size()*sizeof(float));
 return std::cout?EXIT_SUCCESS:EXIT_FAILURE;
}

#include <shell-mpc/overlay/gpu/scene.h>
#include <EQCurveDisplay/EQCurveDisplay.h>
#include <SpectrumDisplay/SpectrumDisplay.h>
#include <array>
#include <memory>
int main(){namespace gpu=synthyboy_mpc::overlay::gpu;using namespace synthyboy::mpcui;auto data=std::make_unique<gpu::SceneData>();gpu::SceneBuilder scene(*data);scene.begin(gpu::kKindUi,0,1280,628);std::array<CurveSample,64> samples{};synthyboy::dsp::ParametricEQ eq;if(!eq.prepare(48000)||!sampleEQCurve(eq,20,20000,samples.data(),samples.size()))return 1;float scratch[64];const PlotRect rect{10,10,640,240};if(!emitEQCurve(scene,samples.data(),samples.size(),false,rect,{-12,12},{0xffffffffu},scratch,64,gpu::kMaxCurve))return 2;double db[4]={-80,-50,-30,0};if(!emitSpectrum(scene,db,4,48000,20,20000,rect,{-90,0},{0xffffffffu},64,scratch,64,gpu::kMaxCurve))return 3;return scene.overflow||data->numPoints!=128?4:0;}

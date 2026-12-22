#include <EQEngine/EQEngine.h>
#include <EQEngine/AnalyzerWorker.h>
#include <EQMatch/EQMatch.h>
#include <cmath>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy;constexpr double fs=48000;constexpr std::size_t n=256;plugin::EQEngine engine;CHECK(engine.prepare(fs));engine.configureAnalyzerStopped(true);plugin::AnalyzerWorker worker(n,n,plugin::AnalyzerSource::PreLeft,dsp::WindowFunction::Rectangular);dsp::MatchCaptureSession match({750,1500,3000},fs);
 std::array<float,n> l{},r{},ext{};auto run=[&](dsp::CaptureRole role,plugin::AnalyzerSource source,double amplitude){worker.select(source);if(!match.start(role))return false;bool accepted=true;for(int block=0;block<4;++block){for(std::size_t i=0;i<n;++i){l[i]=r[i]=static_cast<float>(amplitude*std::cos(2*dsp::pi*8*i/n));ext[i]=static_cast<float>(2*amplitude*std::cos(2*dsp::pi*8*i/n));}if(!engine.process(l.data(),r.data(),n,ext.data(),ext.data()))return false;worker.drain(engine,8,[&](std::uint64_t end,const double* a,const double*,std::size_t bins){accepted=match.addFrame(end,a,bins)&&accepted;});}return match.stop()&&accepted;};
 CHECK(run(dsp::CaptureRole::Source,plugin::AnalyzerSource::PreLeft,.2));CHECK(run(dsp::CaptureRole::Reference,plugin::AnalyzerSource::ExternalLeft,.2));auto points=match.compare();CHECK(points&&std::abs((*points)[1].referenceDb-(*points)[1].sourceDb-20*std::log10(2.))<1e-6);CHECK(dsp::matchEQ(fs,*points,1));return EXIT_SUCCESS;}

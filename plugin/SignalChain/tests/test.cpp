#include <SignalChain/SignalChain.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy;dsp::ParametricEQ eq;CHECK(eq.prepare(48000));plugin::SignalChain s;plugin::AdvancedConfig c;c.linearPhaseTaps=65;c.spectralFFT=128;c.spectral.rangeDb=0;CHECK(s.configure(48000,eq,c));CHECK(s.latency()==160&&s.phaseLatency()==32);for(std::size_t i=0;i<500;++i){double l=i==0?.25:0,r=i==0?-.5:0,dl=l,dr=r;s.staticEQ(eq,l,r);s.advanced(l,r);s.alignDry(dl,dr);CHECK(std::abs(l-dl)<2e-6&&std::abs(r-dr)<2e-6);}
 c.oversampling=4;c.character=dsp::CharacterMode::Subtle;CHECK(s.configure(48000,eq,c));CHECK(s.latency()==192);c.spectralFFT=127;CHECK(!s.configure(48000,eq,c)&&s.latency()==192);c.spectralFFT=0;dsp::BandConfig b;b.placement=dsp::Placement::Mid;CHECK(eq.configure(0,b));CHECK(!s.configure(48000,eq,c)&&s.latency()==192);c.linearPhaseTaps=0;CHECK(s.configure(48000,eq,c)&&s.latency()==32);s.reset();double l=0,r=0;s.advanced(l,r);CHECK(l==0&&r==0);return EXIT_SUCCESS;}

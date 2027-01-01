#include <EQEngine/EQEngine.h>
#include "AllocationProbe.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
using namespace synthyboy;
int main(){
 constexpr double fs=48000;constexpr std::size_t n=1024;
 auto engine=std::make_unique<plugin::EQEngine>();auto other=std::make_unique<plugin::EQEngine>();
 std::array<float,n> l{},r{},a{},b{};
 CHECK(engine->prepare(fs));
 // Character fades from its sample offset on, dither switches there; neither allocates on the audio thread.
 auto character=engine->prepareCharacterAutomation(32,dsp::CharacterMode::Warm);
 auto dither=engine->prepareDitherAutomation(96,16);CHECK(character&&dither&&!engine->prepareDitherAutomation(1,12));
 std::array<plugin::EQEngine::AutomationEvent,2> events{*character,*dither};l.fill(.4f);r.fill(-.4f);
 allocation_probe::start();const bool ok=engine->processAutomated(l.data(),r.data(),n,events.data(),events.size());auto alloc=allocation_probe::stop();CHECK(ok&&!alloc.allocations&&!alloc.deallocations);
 dsp::CharacterProcessing reference;std::array<double,n> shaped{};CHECK(reference.configure(dsp::CharacterMode::Clean,1));
 for(std::size_t i=0;i<n;++i){if(i==32)CHECK(reference.setModeSameLatency(dsp::CharacterMode::Warm));shaped[i]=reference.process(.4f);}
 CHECK(shaped[n-1]<.38&&shaped[40]>.3999);
 for(std::size_t i=0;i<32;++i){CHECK(l[i]==.4f&&r[i]==-.4f);}
 for(std::size_t i=32;i<96;++i){CHECK(std::abs(l[i]-shaped[i])<1e-7&&r[i]==-l[i]);}
 for(std::size_t i=96;i<n;++i){CHECK(std::abs(l[i]-shaped[i])<2./32768&&std::round(l[i]*32768)==l[i]*32768);}
 // Limiter numeric controls at sample offset; changes to its delay topology require prepared state recall.
 CHECK(engine->prepare(fs));dsp::LimiterConfig limiter;limiter.enabled=true;limiter.lookaheadMs=0;limiter.thresholdDb=limiter.ceilingDb=limiter.releaseMs=0;CHECK(engine->configureLimiter(limiter));
 auto changed=limiter;changed.thresholdDb=-6;changed.channelLink=.5;auto lim=engine->prepareLimiterAutomation(37,changed);CHECK(lim);changed.lookaheadMs=1;CHECK(!engine->prepareLimiterAutomation(37,changed));changed=limiter;changed.mode=dsp::LimiterMode::TruePeak;CHECK(!engine->prepareLimiterAutomation(37,changed));l.fill(.1f);r.fill(-.1f);
 allocation_probe::start();const bool limitOK=engine->processAutomated(l.data(),r.data(),n,&*lim,1);alloc=allocation_probe::stop();CHECK(limitOK&&!alloc.allocations&&!alloc.deallocations);
 for(std::size_t i=0;i<n;++i){CHECK(std::abs(l[i]-(i<37?.1:.1*std::pow(10.,.3)))<1e-7&&r[i]==-l[i]);}
 CHECK(engine->prepare(fs));l.fill(.1f);r.fill(.2f);CHECK(!engine->processAutomated(l.data(),r.data(),n,&*lim,1)&&l[0]==.1f&&r[n-1]==.2f);
 // Dynamic configuration crossfades at the requested input offset and is block-partition invariant.
 CHECK(engine->prepare(fs)&&other->prepare(fs));dsp::DynamicConfig dynamic;dynamic.enabled=true;dynamic.trigger=dsp::TriggerMode::Free;dynamic.attackMs=dynamic.releaseMs=0;dynamic.thresholdDb=-40;dynamic.ratio=10;dynamic.kneeDb=0;dynamic.rangeDb=-12;
 for(std::size_t i=0;i<n;++i){l[i]=r[i]=static_cast<float>(.2*std::cos(2*dsp::pi*1000*i/fs));}
 a=l;b=r;const auto original=l;
 auto d1=engine->prepareDynamicAutomation(91,0,dynamic,40),d2=other->prepareDynamicAutomation(27,0,dynamic,40);CHECK(d1&&d2);
 allocation_probe::start();const bool dynOK=engine->processAutomated(l.data(),r.data(),n,&*d1,1);alloc=allocation_probe::stop();CHECK(dynOK&&!alloc.allocations&&!alloc.deallocations);
 CHECK(other->processAutomated(a.data(),b.data(),64,nullptr,0)&&other->processAutomated(a.data()+64,b.data()+64,n-64,&*d2,1));
 double before=0,after=0;for(std::size_t i=0;i<n;++i){CHECK(a[i]==l[i]&&b[i]==r[i]);if(i<91)CHECK(l[i]==original[i]);if(i>=512){before+=original[i]*original[i];after+=l[i]*l[i];}}
 CHECK(after<before*.3);
 auto d3=engine->prepareDynamicAutomation(4,0,dynamic,100),d4=engine->prepareDynamicAutomation(6,0,std::nullopt,0);CHECK(d3&&d4);events={*d3,*d4};l.fill(.2f);r.fill(-.2f);CHECK(!engine->processAutomated(l.data(),r.data(),n,events.data(),2)&&l[n-1]==.2f);
 // Scale is a prepared whole-bank transaction. Subsequent band events may explicitly target the new scale.
 CHECK(engine->prepare(fs)&&other->prepare(fs));dsp::BandConfig band;band.gain=6;CHECK(engine->bands().configure(0,band)&&other->bands().configure(0,band));
 std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity> bank{};bank[0]=band;
 auto scalePlan=std::make_unique<plugin::EQEngine::GainScalePlan>();auto scalePlan2=std::make_unique<plugin::EQEngine::GainScalePlan>();
 auto scale=engine->prepareGainScaleAutomation(128,bank,0,*scalePlan,0);auto scale2=other->prepareGainScaleAutomation(64,bank,0,*scalePlan2,0);band.gain=12;
 auto later=engine->prepareBandAutomation(200,0,band,0,0.),later2=other->prepareBandAutomation(136,0,band,0,0.);CHECK(scale&&scale2&&later&&later2);
 for(std::size_t i=0;i<n;++i){l[i]=r[i]=static_cast<float>(.2*std::cos(2*dsp::pi*1000*i/fs));}
 a=l;b=r;const auto input=l;events={*scale,*later};
 allocation_probe::start();const bool scaleOK=engine->processAutomated(l.data(),r.data(),n,events.data(),2);alloc=allocation_probe::stop();CHECK(scaleOK&&!alloc.allocations&&!alloc.deallocations);
 events={*scale2,*later2};CHECK(other->processAutomated(a.data(),b.data(),64,nullptr,0)&&other->processAutomated(a.data()+64,b.data()+64,n-64,events.data(),2));
 // The band becomes flat at the offset. Its filter keeps its state, so the difference continues from the last sample and rings out within 4 ms.
 for(std::size_t i=0;i<n;++i){CHECK(l[i]==a[i]&&r[i]==b[i]);if(i>=128+192)CHECK(std::abs(l[i]-input[i])<1e-7);}
 CHECK(std::abs((l[128]-input[128])-(l[127]-input[127]))<.04);
 auto readback=engine->prepareBandAutomation(0,0,band,0);CHECK(readback&&engine->processAutomated(l.data(),r.data(),n,&*readback,1));
 // Spectral targets are scheduled at input offsets, but only become active at a frame boundary.
 dsp::SpectralDynamics spectral(128,fs);dsp::SpectralConfig base;base.rangeDb=0;base.thresholdDb=-40;base.ratio=10;base.attackMs=base.releaseMs=0;CHECK(spectral.configure(base));auto spectralConfig=base;spectralConfig.rangeDb=-12;
 auto specPlan=spectral.prepareConfig(spectralConfig);CHECK(specPlan);for(std::size_t i=0;i<70;++i)spectral.process(.2*std::cos(2*dsp::pi*8*i/128.));CHECK(spectral.schedule(*specPlan));
 for(std::size_t i=70;i<95;++i){spectral.process(.2*std::cos(2*dsp::pi*8*i/128.));CHECK(spectral.gainDb()[8]==0);}
 spectral.process(.2*std::cos(2*dsp::pi*8*95/128.));CHECK(spectral.gainDb()[8]<-10);
 CHECK(engine->prepare(fs)&&other->prepare(fs));plugin::AdvancedConfig advanced;advanced.spectralFFT=128;advanced.spectral=base;CHECK(engine->configureAdvanced(advanced)&&other->configureAdvanced(advanced));
 auto se=engine->prepareSpectralAutomation(70,spectralConfig),se2=other->prepareSpectralAutomation(25,spectralConfig);CHECK(se&&se2);for(std::size_t i=0;i<n;++i){l[i]=r[i]=static_cast<float>(.2*std::cos(2*dsp::pi*8*i/128.));}
 a=l;b=r;
 allocation_probe::start();const bool specOK=engine->processAutomated(l.data(),r.data(),n,&*se,1);alloc=allocation_probe::stop();CHECK(specOK&&!alloc.allocations&&!alloc.deallocations);
 CHECK(other->processAutomated(a.data(),b.data(),45,nullptr,0)&&other->processAutomated(a.data()+45,b.data()+45,n-45,&*se2,1));for(std::size_t i=0;i<n;++i)CHECK(l[i]==a[i]&&r[i]==b[i]);
 CHECK(engine->prepare(fs));CHECK(!engine->prepareSpectralAutomation(0,spectralConfig));advanced={};advanced.character=dsp::CharacterMode::Warm;advanced.oversampling=4;CHECK(engine->configureAdvanced(advanced));CHECK(engine->prepareCharacterAutomation(0,dsp::CharacterMode::Subtle)&&!engine->prepareCharacterAutomation(0,dsp::CharacterMode::Clean));
 return EXIT_SUCCESS;
}

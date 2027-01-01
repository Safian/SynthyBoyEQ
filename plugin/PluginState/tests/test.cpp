#include <PluginState/PluginState.h>
#include <iostream>
#include <cmath>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy;plugin::PluginConfig s;dsp::BandConfig b;b.frequency=1337.123456;b.gain=-7;s.bands[3]=b;dsp::DynamicConfig d;d.enabled=true;d.autoTiming=true;d.thresholdDb=-27;d.source=dsp::DetectorSource::External;d.stereoLink=35.;s.dynamics[3]=d;s.output.outputGainDb=4;s.output.width=120;s.output.swap=true;s.output.invertPolarity=true;s.limiter.enabled=true;s.limiter.mode=dsp::LimiterMode::TruePeak;s.limiter.lookaheadMs=1;s.advanced.linearPhaseTaps=65;s.advanced.spectralFFT=128;s.advanced.spectral.stereoLink=true;s.advanced.spectral.autoTiming=true;s.advanced.spectral.autoThreshold=true;s.advanced.spectral.autoRange=true;s.advanced.spectral.externalSidechain=true;s.advanced.character=dsp::CharacterMode::Warm;s.advanced.oversampling=2;s.ditherBits=24;
 auto encoded=plugin::encodePluginState(48000,s);CHECK(encoded);auto decoded=plugin::decodePluginState(48000,*encoded);CHECK(decoded&&decoded->advanced.spectral.autoTiming&&decoded->advanced.spectral.autoThreshold&&decoded->advanced.spectral.autoRange&&decoded->dynamics[3]->autoTiming&&decoded->dynamics[3]->stereoLink==35.&&decoded->advanced.spectral.stereoLink&&plugin::encodePluginState(48000,*decoded)==encoded);CHECK(decoded->advanced.spectral.externalSidechain);for(char other:{'1','7','9'}){auto text=*encoded;text[12]=other;CHECK(!plugin::decodePluginState(48000,text));}auto e=plugin::prepareEngine(48000,*decoded);CHECK(e&&e->latency()==32+128+47+48+dsp::TruePeakInterpolator::support);auto* old=e.get();auto bad=s;bad.advanced.linearPhaseTaps=64;CHECK(!plugin::restoreEngine(e,48000,bad)&&e.get()==old);bad=s;bad.bands[3]->placement=dsp::Placement::Side;CHECK(plugin::prepareEngine(48000,bad)); // linear phase takes every placement
 bad=s;bad.advanced.spectralFFT=0;bad.advanced.spectral.ratio=0;CHECK(!plugin::encodePluginState(48000,bad));CHECK(!plugin::decodePluginState(48000,*encoded+"junk"));auto wrong=*encoded;wrong[12]='9';CHECK(!plugin::decodePluginState(48000,wrong));auto duplicate=*encoded;auto line=duplicate.find("DYNAMIC ");duplicate.insert(line,duplicate.substr(line,duplicate.find('\n',line)-line+1));CHECK(!plugin::decodePluginState(48000,duplicate));
 s={};s.output.bypass=true;CHECK(plugin::restoreEngine(e,48000,s)&&e->latency()==0);float l=.3f,r=-.2f;CHECK(e->process(&l,&r,1)&&l==.3f&&r==-.2f);
 s={};b={};b.type=dsp::FilterType::HighCut;b.cutSlope=18.5;b.brickwall=true;s.bands[0]=b;s.advanced.linearPhaseTaps=257;s.advanced.spectral.density=.25;s.staticGainScale=60;d.autoThreshold=true;s.dynamics[0]=d;auto v2=plugin::encodePluginState(48000,s);CHECK(v2);auto r2=plugin::decodePluginState(48000,*v2);CHECK(r2&&r2->bands[0]->brickwall&&r2->bands[0]->cutSlope==18.5&&r2->advanced.spectral.density==.25&&r2->staticGainScale==60&&r2->dynamics[0]->autoThreshold);s.advanced.linearPhaseTaps=0;CHECK(!plugin::encodePluginState(48000,s));s.bands[0].reset();s.advanced.naturalPhaseTaps=128;auto natural=plugin::encodePluginState(48000,s);CHECK(natural&&plugin::decodePluginState(48000,*natural)->advanced.naturalPhaseTaps==128);
// Persistent band ids and the id counter survive; bands without an id get one in slot order.
{plugin::PluginConfig p;p.bands[4]=dsp::BandConfig{};p.bands[4]->id=5;p.bands[1]=dsp::BandConfig{};p.bands[1]->id=2;p.nextBandId=9;
 auto text=plugin::encodePluginState(48000,p);CHECK(text&&text->rfind("SBEQ-PLUGIN 8",0)==0);auto back=plugin::decodePluginState(48000,*text);
 CHECK(back&&back->bands[4]->id==5&&back->bands[1]->id==2&&back->nextBandId==9);
 plugin::PluginConfig fresh;fresh.bands[6]=dsp::BandConfig{};fresh.bands[3]=dsp::BandConfig{};auto freshText=plugin::encodePluginState(48000,fresh);CHECK(freshText);
 auto assigned=plugin::decodePluginState(48000,*freshText);CHECK(assigned&&assigned->bands[3]->id==1&&assigned->bands[6]->id==2&&assigned->nextBandId==3);}
// Reject every strict prefix before the complete END token and unknown fields.
for(std::size_t n=0;n<encoded->rfind("END")+3;++n)
 CHECK(!plugin::decodePluginState(48000,encoded->substr(0,n)));
for(auto field:{"FUTURE 1\n","OUTPUT 0 0 0\n","DYNAMIC -1\n"}){
 auto broken=*encoded;broken.insert(broken.rfind("END"),field);
 CHECK(!plugin::decodePluginState(48000,broken));
}
for(auto count:{"-1","0","4294967296"}){
 auto broken=*encoded;auto pos=broken.find("NEXT_BAND_ID ")+13;
 broken.replace(pos,broken.find('\n',pos)-pos,count);
 CHECK(!plugin::decodePluginState(48000,broken));
}
CHECK(!plugin::decodePluginState(48000,*encoded+std::string(plugin::pluginStateByteLimit,' ')));
// Rate is supplied by the recipient. Transient audition must not survive.
{
 plugin::PluginConfig saved;saved.output.monitor=dsp::OutputMonitor::Side;saved.bands[0]=dsp::BandConfig{};
 auto bytes=plugin::encodePluginState(48000,saved);CHECK(bytes);
 for(double rate:{44100.,96000.}){
  auto read=plugin::decodePluginState(rate,*bytes);
  CHECK(read&&read->output.monitor==dsp::OutputMonitor::Off&&read->bands[0]->frequency==saved.bands[0]->frequency);
 }
 saved.bands[0]->frequency=19000;
 bytes=plugin::encodePluginState(48000,saved);CHECK(bytes);
 const auto low=plugin::decodePluginState(32000,*bytes);CHECK(low&&low->bands[0]->frequency==19000);   // runs at the top of the band, stays stored
 CHECK(plugin::restoreEngine(e,32000,saved));
 auto* before=e.get();saved.bands[0]->frequency=31000;CHECK(!plugin::restoreEngine(e,96000,saved)&&e.get()==before);
}
// A rebuilt engine hands the dynamic stage the gain of its static band: the full Range of the opposite gain is flat.
{
 plugin::PluginConfig c;c.staticGainScale=50;dsp::BandConfig band;band.gain=12;band.q=1;c.bands[0]=band;dsp::DynamicConfig dyn;dyn.enabled=true;dyn.trigger=dsp::TriggerMode::Free;dyn.q=1;dyn.rangeDb=-6;dyn.thresholdDb=-80;dyn.ratio=100;dyn.kneeDb=0;dyn.attackMs=0;dyn.releaseMs=5000;c.dynamics[0]=dyn;
 auto engine=plugin::prepareEngine(48000,c);CHECK(engine);
 float x[9600],y[9600],in[9600];for(int n=0;n<9600;++n)in[n]=x[n]=y[n]=.1f*static_cast<float>(std::sin(2*dsp::pi*1600*n/48000));
 CHECK(engine->process(x,y,9600));for(int n=4800;n<9600;++n)CHECK(std::abs(x[n]-in[n])<1e-4f);
}
return EXIT_SUCCESS;}

#include <PluginState/PluginState.h>
#include <iostream>
#include <fstream>
#include <iterator>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy;plugin::PluginConfig s;dsp::BandConfig b;b.frequency=1337.123456;b.gain=-7;s.bands[3]=b;dsp::DynamicConfig d;d.enabled=true;d.autoTiming=true;d.thresholdDb=-27;d.source=dsp::DetectorSource::External;s.dynamics[3]=d;s.output.outputGainDb=4;s.output.width=120;s.output.swap=true;s.output.invertPolarity=true;s.limiter.enabled=true;s.limiter.mode=dsp::LimiterMode::TruePeak;s.limiter.lookaheadMs=1;s.advanced.linearPhaseTaps=65;s.advanced.spectralFFT=128;s.advanced.spectral.stereoLink=true;s.advanced.spectral.autoTiming=true;s.advanced.spectral.autoThreshold=true;s.advanced.spectral.autoRange=true;s.advanced.spectral.externalSidechain=true;s.advanced.character=dsp::CharacterMode::Warm;s.advanced.oversampling=2;s.ditherBits=24;
 auto encoded=plugin::encodePluginState(48000,s);CHECK(encoded);auto decoded=plugin::decodePluginState(48000,*encoded);CHECK(decoded&&decoded->advanced.spectral.autoTiming&&decoded->advanced.spectral.autoThreshold&&decoded->advanced.spectral.autoRange&&decoded->dynamics[3]->autoTiming&&decoded->advanced.spectral.stereoLink&&plugin::encodePluginState(48000,*decoded)==encoded);CHECK(decoded->advanced.spectral.externalSidechain);auto legacy5=*encoded;{const auto at=legacy5.find("NEXT_BAND_ID");legacy5.erase(at,legacy5.find('\n',at)-at+1);}legacy5[12]='5';auto spectralEnd5=legacy5.find('\n',legacy5.find("SPECTRAL "));legacy5.erase(spectralEnd5-2,2);auto decoded5=plugin::decodePluginState(48000,legacy5);CHECK(decoded5&&!decoded5->advanced.spectral.externalSidechain);auto legacy4=legacy5;legacy4[12]='4';auto spectralEnd4=legacy4.find('\n',legacy4.find("SPECTRAL "));legacy4.erase(spectralEnd4-4,4);auto decoded4=plugin::decodePluginState(48000,legacy4);CHECK(decoded4&&decoded4->advanced.spectral.autoTiming&&!decoded4->advanced.spectral.autoThreshold&&!decoded4->advanced.spectral.autoRange);auto legacy3=legacy4;legacy3[12]='3';const auto dynamicEnd=legacy3.find('\n',legacy3.find("DYNAMIC "));legacy3.erase(dynamicEnd-2,2);const auto spectralEnd3=legacy3.find('\n',legacy3.find("SPECTRAL "));legacy3.erase(spectralEnd3-2,2);auto decoded3=plugin::decodePluginState(48000,legacy3);CHECK(decoded3&&!decoded3->advanced.spectral.autoTiming&&!decoded3->dynamics[3]->autoTiming&&decoded3->advanced.spectral.stereoLink);auto legacy2=legacy3;legacy2[12]='2';const auto spectralEnd=legacy2.find('\n',legacy2.find("SPECTRAL "));legacy2.erase(spectralEnd-2,2);auto decoded2=plugin::decodePluginState(48000,legacy2);CHECK(decoded2&&!decoded2->advanced.spectral.stereoLink);auto e=plugin::prepareEngine(48000,*decoded);CHECK(e&&e->latency()==32+128+32+48+dsp::TruePeakInterpolator::support);auto* old=e.get();auto bad=s;bad.advanced.linearPhaseTaps=64;CHECK(!plugin::restoreEngine(e,48000,bad)&&e.get()==old);bad=s;bad.bands[3]->placement=dsp::Placement::Side;CHECK(!plugin::restoreEngine(e,48000,bad)&&e.get()==old);bad=s;bad.advanced.spectralFFT=0;bad.advanced.spectral.ratio=0;CHECK(!plugin::encodePluginState(48000,bad));CHECK(!plugin::decodePluginState(48000,*encoded+"junk"));auto wrong=*encoded;wrong[12]='9';CHECK(!plugin::decodePluginState(48000,wrong));auto duplicate=*encoded;auto line=duplicate.find("DYNAMIC ");duplicate.insert(line,duplicate.substr(line,duplicate.find('\n',line)-line+1));CHECK(!plugin::decodePluginState(48000,duplicate));
 s={};s.output.bypass=true;CHECK(plugin::restoreEngine(e,48000,s)&&e->latency()==0);float l=.3f,r=-.2f;CHECK(e->process(&l,&r,1)&&l==.3f&&r==-.2f);
 // Actual 0.1.5-exported v1 fixture, including an old band-state payload.
 std::ifstream fixture(SBEQ_V1_FIXTURE);CHECK(fixture);const std::string legacy((std::istreambuf_iterator<char>(fixture)),{});auto oldState=plugin::decodePluginState(48000,legacy);CHECK(oldState&&oldState->bands[5]&&oldState->bands[5]->cutSlope==18&&oldState->dynamics[2]&&oldState->dynamics[2]->thresholdDb==-27);CHECK(!oldState->dynamics[2]->autoThreshold&&oldState->advanced.spectral.density==1&&oldState->advanced.naturalPhaseTaps==0&&oldState->staticGainScale==100);auto migrated=plugin::encodePluginState(48000,*oldState);CHECK(migrated&&migrated->find("SBEQ-PLUGIN 7")==0&&plugin::decodePluginState(48000,*migrated));
 s={};b={};b.type=dsp::FilterType::HighCut;b.cutSlope=18.5;b.brickwall=true;s.bands[0]=b;s.advanced.linearPhaseTaps=257;s.advanced.spectral.density=.25;s.staticGainScale=60;d.autoThreshold=true;s.dynamics[0]=d;auto v2=plugin::encodePluginState(48000,s);CHECK(v2);auto r2=plugin::decodePluginState(48000,*v2);CHECK(r2&&r2->bands[0]->brickwall&&r2->bands[0]->cutSlope==18.5&&r2->advanced.spectral.density==.25&&r2->staticGainScale==60&&r2->dynamics[0]->autoThreshold);s.advanced.linearPhaseTaps=0;CHECK(!plugin::encodePluginState(48000,s));s.bands[0].reset();s.advanced.naturalPhaseTaps=128;auto natural=plugin::encodePluginState(48000,s);CHECK(natural&&plugin::decodePluginState(48000,*natural)->advanced.naturalPhaseTaps==128);
// Schema 7 keeps persistent band ids and the id counter; older schemas get ids in slot order.
{plugin::PluginConfig p;p.bands[4]=dsp::BandConfig{};p.bands[4]->id=5;p.bands[1]=dsp::BandConfig{};p.bands[1]->id=2;p.nextBandId=9;
 auto text=plugin::encodePluginState(48000,p);CHECK(text&&text->rfind("SBEQ-PLUGIN 7",0)==0);auto back=plugin::decodePluginState(48000,*text);
 CHECK(back&&back->bands[4]->id==5&&back->bands[1]->id==2&&back->nextBandId==9);
 plugin::PluginConfig fresh;fresh.bands[6]=dsp::BandConfig{};fresh.bands[3]=dsp::BandConfig{};auto legacyText=plugin::encodePluginState(48000,fresh);CHECK(legacyText);
 auto assigned=plugin::decodePluginState(48000,*legacyText);CHECK(assigned&&assigned->bands[3]->id==1&&assigned->bands[6]->id==2&&assigned->nextBandId==3);}
// v6 has all spectral flags but no persistent IDs (nested bands schema 2).
{
 auto v6=*encoded;
 v6[12]='6';
 v6.replace(v6.find("SBEQ-BANDS 3"),12,"SBEQ-BANDS 2");
 const auto endBand=v6.find("\n\"");
 CHECK(endBand!=std::string::npos);
 v6.erase(v6.rfind(' ',endBand),endBand-v6.rfind(' ',endBand));
 const auto pos=v6.find("NEXT_BAND_ID ");
 v6.erase(pos,v6.find('\n',pos)-pos+1);
 auto migrated6=plugin::decodePluginState(48000,v6);
 CHECK(migrated6&&migrated6->advanced.spectral.externalSidechain&&migrated6->bands[3]->id==1);
 CHECK(plugin::encodePluginState(48000,*migrated6)==encoded);
}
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
 CHECK(!plugin::decodePluginState(32000,*bytes));
 auto* before=e.get();CHECK(!plugin::restoreEngine(e,32000,saved)&&e.get()==before);
}
return EXIT_SUCCESS;}

// Host parameter order: usage `test_MPCHostParams` checks params.lock; `test_MPCHostParams --print` writes the keys.
#include <SDKAdapter/ChoiceListClose.h>
#include <SDKAdapter/HostControlChanges.h>
#include <SDKAdapter/HostParams.h>
#include <SDKAdapter/HostValueText.h>
#include <SDKAdapter/BandPalette.h>
#include <SDKAdapter/DisplayTelemetry.h>
#include <fstream>
#include <limits>
#include <iostream>
#include <set>
#include <string_view>
using namespace synthyboy;
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": "#x"\n";return 1;}}while(0)
int main(int argc,char** argv){
 const auto params=mpc::hostParams();
 if(argc>1&&std::string_view(argv[1])=="--print"){for(const auto& p:params)std::cout<<p.id<<'\n';return 0;}
 // Value text never needs the table: an out-of-range index is refused by the index alone (formatValue compares with numParams()).
 { std::string t;CHECK(!mpc::hostValueText(-1,.5f,44100.,t)&&!mpc::hostValueText(int(params.size()),.5f,44100.,t)&&!mpc::hostValueText(100000,.5f,44100.,t)); }
 // Ids are unique: the SDK stores state by id.
 std::set<std::string> ids;for(const auto& p:params)CHECK(ids.insert(p.id).second);
 // The index constants used by the plugin and the skins agree with the table.
 CHECK(params[0].id=="reserved"&&params[0].kind==mpc::HostParam::Kind::Bool);
 CHECK(params[mpc::bandHostIndex(0,0)].id=="b1_frequencyHz"&&params[mpc::bandHostIndex(23,0)].id=="b24_frequencyHz");
 CHECK(params[mpc::pageHostBase].id==std::string(mpc::pageHostFields[0].tab)+"_"+std::string(mpc::pageHostFields[0].key));
 CHECK(params[mpc::pageHostBase+mpc::pageHostCount].id=="selected_band");
 CHECK(params[mpc::dynamicHostIndex(1,0)].id.rfind("d2_",0)==0);
 CHECK(params[mpc::dynamicProxyBase].id=="selected_dynamic_thresholdDb");
 CHECK(params[mpc::limiterHostBase].id=="limiter_enabled");
 CHECK(mpc::actionHostBase==367&&std::size_t(mpc::actionHostBase)==std::size_t(mpc::limiterHostBase)+mpc::LimiterHostValues{}.size());
 CHECK(mpc::hostParamCount==503&&mpc::hostParamTotal==635&&params.size()==std::size_t(mpc::completeHostParamTotal));
 CHECK(params[mpc::advBase].id=="out_gainScale"&&params[mpc::advProxyBase].id=="selected_cutSlopeFine"&&params[mpc::slotHostIndex(23,mpc::ScLpf)].id=="d24_lpf");
 CHECK(mpc::slotProxyIndex(mpc::FlatTiltSlope)==655&&mpc::slotHostIndex(0,mpc::FlatTiltSlope)==656&&mpc::slotHostIndex(23,mpc::FlatTiltSlope)==679);
 // UI-only, reserved, proxy, momentary action and readout parameters must not be marked automatable.
 {
  const auto isAuto=[&](std::string_view id){return mpc::hostParamAutomatable(id);};
  CHECK(!isAuto("reserved")&&!isAuto("overlay_instance")&&!isAuto("view_list")&&!isAuto("view_range")&&!isAuto("chip_page"));
  CHECK(!isAuto("act_undo")&&!isAuto("act_band_delete")&&!isAuto("selected_band")&&!isAuto("selected_frequencyHz")&&!isAuto("selected_solo"));
  CHECK(!isAuto("adv_state")&&!isAuto("adv_latencyTotal")&&!isAuto("out_autoGainDb")&&!isAuto("out_autoGainCapture")&&!isAuto("sidechain_listen"));
  CHECK(!isAuto("match_capture_source")&&!isAuto("match_apply")&&!isAuto("match_clear"));
  CHECK(isAuto("b1_frequencyHz")&&isAuto("b1_gainDb")&&isAuto("out_gainScale")&&isAuto("limiter_thresholdDb")&&isAuto("match_amount"));
 }
 {
  mpc::HostControlChanges changes;
  std::array<float,mpc::completeHostParamTotal> sdk{};
  std::vector<int> reads;
  const auto read=[&](int index){reads.push_back(index);return sdk[index];};
  mpc::HostControlChanges::Reader reader(read);
  const auto initialReads=reads.size();
  reads.clear();
  changes.mark(0);
  changes.mark(mpc::slotProxyIndex(mpc::FlatTiltSlope));
  reader.update(changes,read);
  CHECK(initialReads>500&&reads.empty());
  const int dynamic=mpc::dynamicHostIndex(0,0);
  const int slope=mpc::slotHostIndex(23,mpc::FlatTiltSlope);
  sdk[dynamic]=.125f;
  sdk[slope]=.75f;
  changes.mark(dynamic);
  changes.mark(dynamic);
  changes.mark(slope);
  reader.update(changes,[&](int index){
   const auto value=read(index);
   if(index==dynamic){sdk[dynamic]=.25f;changes.mark(dynamic);}
   return value;
  });
  CHECK((reads==std::vector<int>{dynamic,slope}));
  CHECK(reader.snapshot().pages[0]==.125f&&reader.snapshot().dynamics[0][0]==.125f);
  CHECK(reader.snapshot().extras2[23][mpc::FlatTiltSlope]==.75f);
  reads.clear();
  reader.update(changes,read);
  CHECK(reads==std::vector<int>{dynamic});
  CHECK(reader.snapshot().pages[0]==.25f&&reader.snapshot().dynamics[0][0]==.25f);
  reads.clear();
  reader.update(changes,read);
  CHECK(reads.empty());
 }
 {std::string value;CHECK(mpc::hostValueText(655,2.5f,48000,value)&&value=="+2.5 dB/oct");}
 CHECK(params[mpc::slotProxyIndex(mpc::CutSlopeFine)].choices.size()==32&&params[mpc::slotProxyIndex(mpc::CutSlopeFine)].choices[1]=="6 dB/oct"&&params[mpc::slotProxyIndex(mpc::CutSlopeFine)].choices[31]=="96 dB/oct");
 // Every per-slot value has the proxy kind, range, default and choices; the plugin copies by normalized value.
 for(std::size_t slot=0;slot<24;++slot)for(int f=0;f<mpc::SlotCount;++f){
  const auto& proxy=params[std::size_t(mpc::slotProxyIndex(mpc::SlotIndex(f)))];const auto& own=params[std::size_t(mpc::slotHostIndex(slot,mpc::SlotIndex(f)))];
  CHECK(own.kind==proxy.kind&&own.def==proxy.def&&own.min==proxy.min&&own.max==proxy.max&&own.choices==proxy.choices&&own.curve==proxy.curve);
 }
 // The skin and the plugin decode a normalized value with the same law as mpc::Param (curve l / g / s).
 CHECK(std::abs(mpc::slotPlain(mpc::ScHpf,0.f)-20.f)<1e-3&&std::abs(mpc::slotPlain(mpc::ScLpf,1.f)-20000.f)<1e-1&&std::abs(mpc::slotNorm(mpc::ScHpf,mpc::slotPlain(mpc::ScHpf,.37f))-.37f)<1e-4);
 CHECK(std::abs(mpc::advPlain(mpc::SpectralAttack,mpc::advNorm(mpc::SpectralAttack,200.f))-200.f)<.5f);
 // The appended block: actions, selected-band proxies, then the per-slot extras; ids, kinds and the host index helpers agree.
 CHECK(params[mpc::actionHostBase+mpc::ActUndo].id=="act_undo"&&params[mpc::actionHostBase+mpc::ActSolo].id=="selected_solo"&&params[mpc::actionHostBase+mpc::ActMono].id=="stereo_mono");
 CHECK(params[mpc::actionHostBase+mpc::ActAbSlot].kind==mpc::HostParam::Kind::Choice&&params[mpc::actionHostBase+mpc::ActAbSlot].choices.size()==2);
 for(int a:{mpc::ActUndo,mpc::ActRedo,mpc::ActAbCopy,mpc::ActBandAdd,mpc::ActBandDelete,mpc::ActBandDuplicate,mpc::ActBandSplit,mpc::ActSolo,mpc::ActMono})
  CHECK(params[mpc::actionHostBase+a].kind==mpc::HostParam::Kind::Bool&&params[mpc::actionHostBase+a].def==0.f);
 CHECK(!ids.count("selected_cutSlope")&&mpc::extraFieldCount==5);
 CHECK(params[mpc::extraProxyBase].id=="selected_dynamic_mode"&&params[mpc::extraProxyBase].choices.size()==2);
 CHECK(params[mpc::extraProxyBase+4].id=="selected_dynamic_trigger");
 CHECK(params[mpc::extraHostIndex(0,0)].id=="d1_mode"&&params[mpc::extraHostIndex(23,4)].id=="d24_trigger");
 for(std::size_t slot=0;slot<24;++slot)for(std::size_t f=0;f<mpc::extraFieldCount;++f){
  const auto& proxy=params[std::size_t(mpc::extraProxyBase)+f];const auto& own=params[std::size_t(mpc::extraHostIndex(slot,f))];
  CHECK(own.kind==proxy.kind&&own.def==proxy.def&&own.max==proxy.max&&own.choices==proxy.choices);
  CHECK(own.def==float(std::lround(mpc::extraDefault(f)*(proxy.kind==mpc::HostParam::Kind::Choice?proxy.max:1.f))));
 }
 for(std::size_t slot=0;slot<24;++slot){
  const auto base="b"+std::to_string(slot+1)+"_cutSlope";
  CHECK(!ids.count(base)&&params[mpc::slotHostIndex(slot,mpc::CutSlopeFine)].id==base+"Fine");
 }
 // The fine slope and dynamic options must round-trip independently through a host snapshot.
 {
  plugin::PluginConfig c;c.bands[0]=dsp::BandConfig{};c.bands[0]->type=dsp::FilterType::HighCut;c.dynamics[0]=dsp::DynamicConfig{};
  mpc::ExtraHostValues e{};for(auto& slot:e)slot=mpc::factoryExtras();
  e[0][0]=1;e[0][2]=1;
  auto fine=mpc::factoryExtras2All();fine[0][mpc::CutSlopeFine]=mpc::slotNorm(mpc::CutSlopeFine,7);
  CHECK(mpc::applyExtraHost2(c,e,fine)&&c.bands[0]->cutSlope==24&&c.dynamics[0]->mode==dsp::DynamicsMode::ExpandBelow&&c.dynamics[0]->autoTiming);
  mpc::HostSnapshot snap;snap.extras=e;snap.extras[0]=mpc::factoryExtras();
  mpc::encodeState(c,48000,snap);
  CHECK(snap.extras[0]==e[0]&&snap.extras2[0][mpc::CutSlopeFine]==fine[0][mpc::CutSlopeFine]);
  c.bands[0]->cutSlope=0;c.dynamics[0]->mode=dsp::DynamicsMode::CompressAbove;
  CHECK(mpc::applyExtraHost2(c,snap.extras,snap.extras2)&&c.bands[0]->cutSlope==24&&c.dynamics[0]->mode==dsp::DynamicsMode::ExpandBelow);
 }
 // Every slot starts as a bypassed band at a logical place with the logical type (SlotDefaults.h): low cut, low shelf, bells from low to high, high shelf, high cut.
 {
  const auto type=[&](std::size_t s){return mpc::slotDefaultBand(s).type;};
  CHECK(type(0)==dsp::FilterType::LowCut&&type(1)==dsp::FilterType::LowShelf&&type(2)==dsp::FilterType::Bell&&type(21)==dsp::FilterType::Bell&&type(22)==dsp::FilterType::HighShelf&&type(23)==dsp::FilterType::HighCut);
  for(std::size_t s=0;s<24;++s){const auto b=mpc::slotDefaultBand(s);CHECK(!b.enabled&&b.frequency>=20&&b.frequency<=20000&&(s==0||b.frequency>mpc::slotDefaultBand(s-1).frequency));}
  const auto a=params[mpc::bandHostIndex(0,int(plugin::BandParameter::Enabled))];CHECK(a.def==0.f);
 }
 // Band operations on the host-value bank: add fills the first vacant slot, duplicate and split use the next one, delete restores the factory slot.
 {
  mpc::HostBank bank;for(std::size_t s=0;s<24;++s)mpc::hostSetFactory(bank,s,mpc::hostFactory(s));
  // A modified factory cut must carry its fine slope and dynamics to its copy.
  bank.extras2[0][mpc::CutSlopeFine]=mpc::slotNorm(mpc::CutSlopeFine,2);
  bank.extras[0][0]=1;
  const auto copy=mpc::hostDuplicateBand(bank,0);
  CHECK(copy&&*copy==1&&bank.extras2[1]==bank.extras2[0]&&bank.extras[1]==bank.extras[0]);
  CHECK(mpc::hostEraseBand(bank,0)&&mpc::hostVacant(bank,0)&&!mpc::hostVacant(bank,1));
  CHECK(mpc::hostEraseBand(bank,1)&&mpc::hostVacant(bank,1));
  const auto a=mpc::hostAddBand(bank,48000);CHECK(a&&*a==0&&!mpc::hostVacant(bank,0)&&mpc::hostVacant(bank,1));
  const auto d=mpc::hostDuplicateBand(bank,0);CHECK(d&&*d==1&&bank.bands[1]==bank.bands[0]);
  const auto sp=mpc::hostSplitBand(bank,0,false,48000);CHECK(sp&&*sp==2);
  const auto left=mpc::BandBinding::decode(dsp::BandConfig{},bank.bands[0],48000),right=mpc::BandBinding::decode(dsp::BandConfig{},bank.bands[2],48000);
  CHECK(left&&right&&left->placement==dsp::Placement::Left&&right->placement==dsp::Placement::Right);
  CHECK(!mpc::hostSplitBand(bank,0,false,48000));   // no longer a stereo band
  CHECK(mpc::hostEraseBand(bank,2)&&mpc::hostVacant(bank,2));
  for(std::size_t s=0;s<24;++s)mpc::hostAddBand(bank,48000);
  CHECK(!mpc::hostAddBand(bank,48000));   // every slot occupied
 }
// All fixed host slots have a dynamic config, even when bypassed. Sketch
 // must replace stale slots and extras, but never erase active dynamics.
 {
  plugin::PluginConfig state;
  for(std::size_t i=0;i<state.bands.size();++i){
   state.bands[i]=mpc::slotDefaultBand(i);
   state.dynamics[i].emplace().enabled=false;
  }
  std::vector<dsp::BandConfig> fit(1);
  fit.front().gain=6;
  auto sketch=mpc::hostSketchBank(state,fit,44100);
  CHECK(sketch&&!mpc::hostVacant(*sketch,0));
  const auto band=mpc::BandBinding::decode(dsp::BandConfig{},sketch->bands[0],44100);
  CHECK(band&&band->enabled&&std::abs(band->gain-6)<1e-4);
  for(std::size_t i=1;i<state.bands.size();++i)CHECK(mpc::hostVacant(*sketch,i));
  CHECK(!mpc::hostSketchBank(state,{},44100));
  state.dynamics.back()->enabled=true;
  CHECK(!mpc::hostSketchBank(state,fit,44100));
 }
 // Graph-view block (HostView.h): ids, kinds, defaults and index helpers agree.
 {
  using mpc::HostParam;
  CHECK(mpc::viewHostBase==635&&mpc::viewHostTotal==655);
  {
   mpc::ChoiceListWatch w;
   float values[mpc::viewHostTotal]={};
   constexpr int flag=mpc::viewIndex(mpc::ViewList);
   CHECK(params[flag].id=="view_list"&&params[flag].kind==HostParam::Kind::Float&&params[flag].def==0.f);
   const auto get=[&](int i){return values[i];};
   const auto write=[&](float v){values[flag]=v;w.flagChanged(v);};
   CHECK(!w.shouldClose(get));
   for(int k=1;k<=mpc::choiceListCount;++k){
    const float step=float(k)/(mpc::choiceListSteps-1);
    const int index=mpc::choiceListTargets[k-1];
    auto& target=values[index];
    write(step);
    target=1.f-target;   // a choice before the first worker tick
    w.targetWritten(index);
    CHECK(w.shouldClose(get));
    write(0.f);
    write(step);         // reopen without an intervening worker tick
    CHECK(!w.shouldClose(get));
    w.tabShown(mpc::choiceListTabs[k-1]);
    CHECK(!w.shouldClose(get));
    w.targetWritten(mpc::viewIndex(mpc::ViewPan));
    CHECK(!w.shouldClose(get));  // unrelated callback
    w.targetWritten(index);      // same row, no value change
    CHECK(w.shouldClose(get));
    write(step);
    w.tabShown((mpc::choiceListTabs[k-1]+1)%5);
    CHECK(w.shouldClose(get));
    write(0.f);          // state restore cancels a pending close
    CHECK(!w.shouldClose(get));
   }
   for(int k=mpc::choiceListCount+1;k<mpc::choiceListSteps;++k){
    write(float(k)/(mpc::choiceListSteps-1));
    CHECK(w.shouldClose(get));
   }
   for(float v:{-1.f,2.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}){
    write(v);
    CHECK(w.shouldClose(get));
   }
   write(1.f/(mpc::choiceListSteps-1));
   w.targetWritten(mpc::choiceListTargets[0]);
   CHECK(!w.shouldClose([&](int i){
    const auto flagValue=values[i];
    write(0.f);
    write(flagValue);   // reopen while the worker is checking
    return flagValue;
   }));
   w.targetWritten(mpc::choiceListTargets[0]);
   values[flag]=2.f/(mpc::choiceListSteps-1); // new host value visible before the callback
   CHECK(!w.shouldClose(get));
   write(values[flag]);
   CHECK(!w.shouldClose(get));
  }
  CHECK(params[mpc::viewIndex(mpc::ViewRange)].id=="view_range"&&params[mpc::viewIndex(mpc::ViewRange)].choices.size()==4&&params[mpc::viewIndex(mpc::ViewRange)].def==1.f);
  CHECK(params[mpc::viewIndex(mpc::ViewZoom)].choices.size()==7&&params[mpc::viewIndex(mpc::ViewPan)].kind==HostParam::Kind::Float);
  CHECK(params[mpc::viewIndex(mpc::ViewSpectrum)].def==1.f&&params[mpc::viewIndex(mpc::ViewKeys)].def==1.f&&params[mpc::viewIndex(mpc::ViewFullscreen)].id=="view_fullscreen");
  for(auto a:{mpc::ActZoomIn,mpc::ActZoomOut,mpc::ActChipPrev,mpc::ActChipNext,mpc::ViewPiano,mpc::ViewSketch,mpc::ViewMulti})CHECK(params[mpc::viewIndex(a)].kind==HostParam::Kind::Bool&&params[mpc::viewIndex(a)].def==0.f);
  CHECK(params[mpc::viewIndex(mpc::ChipPage)].choices.size()==2&&mpc::chipsPerPage==18&&mpc::chipShown(0,17)&&mpc::chipShown(0,23)&&!mpc::chipShown(0,18)&&mpc::chipShown(1,0)&&!mpc::chipShown(1,5)&&mpc::chipShown(1,6)&&mpc::chipPageFor(20,0)==1&&mpc::chipPageFor(3,1)==0&&mpc::chipPageFor(23,0)==0);
  CHECK(params[mpc::viewIndex(mpc::AnaRtaWeighting)].choices.size()==3&&params[mpc::viewIndex(mpc::AnaCompare)].choices.size()==3&&params[mpc::viewIndex(mpc::AnaRtaAverage)].max==2000.f);
  CHECK(std::size(mpc::viewRanges)==4&&std::size(mpc::viewZooms)==7&&params[mpc::viewIndex(mpc::ViewZoom)].choices.size()==std::size(mpc::viewZooms));
  // GraphView window: zoom 1 shows the whole range, zoom 2 at the lowest / highest pan the lower / upper half of the log axis
  mpc::GraphView v;double lo=0,hi=0;v.window(20000,lo,hi);CHECK(std::abs(lo-20)<1e-9&&std::abs(hi-20000)<1e-6);
  v.zoom=2;v.pan=0;v.window(20000,lo,hi);CHECK(std::abs(lo-20)<1e-9&&std::abs(hi-std::sqrt(20.*20000))<1e-6);
  v.pan=1;v.window(20000,lo,hi);CHECK(std::abs(hi-20000)<1e-6&&std::abs(lo-std::sqrt(20.*20000))<1e-6);
  // the band colour table has the five design colours from slot 1, 4, 8, 12, 18
  CHECK(mpc::bandColourCount==5&&mpc::bandColour(2).rgb==mpc::bandColour(0).rgb&&mpc::bandColour(3).rgb!=mpc::bandColour(2).rgb&&mpc::bandColour(23).rgb==mpc::bandColour(17).rgb);
 }
 // params.lock records the current index contract shared by automation, Q-Links and skins.
 std::ifstream in(PARAMS_LOCK);CHECK(bool(in));
 std::vector<std::string> locked;for(std::string line;std::getline(in,line);)if(!line.empty())locked.push_back(line);
 for(std::size_t i=0;i<locked.size()&&i<params.size();++i)if(locked[i]!=params[i].id){
  std::cerr<<"params.lock: index "<<i<<" was '"<<locked[i]<<"' and is now '"<<params[i].id<<"'\n";return 1;
 }
 // Value text of the normalized proxies is physical (frequency, gain, Q, dynamics); choice fields keep the SDK default.
 {
  std::string t;const double fs=48000;
  CHECK(mpc::hostValueText(mpc::bandHostIndex(2,0),0.f,fs,t)&&t==mpc::frequencyText(dsp::eq_parameters::frequencyMin));
  CHECK(mpc::hostValueText(mpc::bandHostIndex(2,0),1.f,fs,t)&&t=="23.52 kHz");
  CHECK(mpc::hostValueText(int(mpc::pageHostBase+mpc::pageHostCount)+1,1.f,fs,t)&&t=="23.52 kHz");   // selected_frequencyHz
  CHECK(mpc::hostValueText(mpc::bandHostIndex(0,1),.5f,fs,t)&&t.find(" dB")!=std::string::npos);
  CHECK(mpc::hostValueText(mpc::bandHostIndex(0,2),.5f,fs,t)&&t.find(' ')==std::string::npos&&t.find('.')!=std::string::npos);
  CHECK(!mpc::hostValueText(mpc::bandHostIndex(0,4),.5f,fs,t));   // type choice
  CHECK(!mpc::hostValueText(mpc::limiterHostBase,.5f,fs,t));
  const int stereoBase=int(mpc::pageHostBase)+int(mpc::dynamicFieldCount);   // width, balance, mid, side, swap, input, output, bypass, polarity
  CHECK(mpc::hostValueText(stereoBase,1.f,fs,t)&&t.find('%')!=std::string::npos);
  CHECK(mpc::hostValueText(stereoBase+1,.5f,fs,t)&&t=="C");
  CHECK(mpc::hostValueText(stereoBase+1,1.f,fs,t)&&t=="R 100");
  CHECK(mpc::hostValueText(stereoBase+2,.5f,fs,t)&&t.find(" dB")!=std::string::npos);
  CHECK(mpc::hostValueText(stereoBase+6,.5f,fs,t)&&t.find(" dB")!=std::string::npos);
  CHECK(!mpc::hostValueText(stereoBase+4,.5f,fs,t)&&!mpc::hostValueText(stereoBase+7,.5f,fs,t));   // swap, bypass stay on/off
 }
 if(locked.size()!=params.size()){
  std::cerr<<"params.lock has "<<locked.size()<<" keys, the table "<<params.size()<<": append new keys with `test_MPCHostParams --print`\n";return 1;
 }
 return 0;
}

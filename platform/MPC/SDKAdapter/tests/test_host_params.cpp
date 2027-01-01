// Host parameter order: usage `test_MPCHostParams` checks params.lock; `test_MPCHostParams --print` writes the keys.
#include <SDKAdapter/ChoiceListSession.h>
#include <SDKAdapter/HostControlChanges.h>
#include <SDKAdapter/EditGestures.h>
#include <SDKAdapter/HostEdits.h>
#include <SDKAdapter/HostParams.h>
#include <SDKAdapter/FactoryPrograms.h>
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
 // So are the names the MPC shows. They fit the SDK's 32-byte name buffer, and the slots read "Band 1 ...", not "B1 ..." or "Parameter 1".
 {
  std::set<std::string> names;
  for(const auto& p:params){
   CHECK(!p.label.empty()&&p.label.size()<=31&&p.label.rfind("Parameter",0)!=0);
   if(!names.insert(p.label).second){std::cerr<<"two parameters are called "<<p.label<<'\n';return 1;}
   if((p.id[0]=='b'||p.id[0]=='d')&&p.id[1]>='0'&&p.id[1]<='9')CHECK(p.label.rfind("Band "+p.id.substr(1,p.id.find('_')-1)+" ",0)==0);
   if(p.id.rfind("DYNAMIC_",0)==0)CHECK(p.label.rfind("Band 1 Dynamic ",0)==0);
  }
 }
 // Every parameter the engine works from reaches its configuration and is read back from there as the same value. No other parameter moves with it.
 {
  const auto kind=[](const mpc::HostParam& p){using K=mpc::HostParam::Kind;return p.kind==K::Bool?mpc::AdvKind::Bool:p.kind==K::Choice?mpc::AdvKind::Choice:p.kind==K::Int?mpc::AdvKind::Int:mpc::AdvKind::Float;};
  const double fs=48000;
  std::vector<float> sdk;
  for(const auto& p:params)sdk.push_back(mpc::normOf(kind(p),p.min,p.max,int(p.choices.size()),p.curve,p.def));
  // Cuts at both ends use the slope, linear phase makes every slope exact, a character is there to oversample, and an active boost gives Auto Gain something to do.
  sdk[mpc::advIndex(mpc::PhaseMode)]=1.f;sdk[mpc::advIndex(mpc::SpectralEnabled)]=1.f;sdk[mpc::advIndex(mpc::OutCharacter)]=.5f;
  sdk[mpc::bandHostIndex(2,int(plugin::BandParameter::Enabled))]=1.f;sdk[mpc::bandHostIndex(2,int(plugin::BandParameter::Gain))]=.75f;
  std::vector<int> inputs;
  mpc::HostControlChanges changes;
  const auto read=[&](int i){return sdk[std::size_t(i)];};
  mpc::HostControlChanges::Reader reader([&](int i){inputs.push_back(i);return read(i);});
  const auto configure=[&](const mpc::HostSnapshot& h)->std::optional<plugin::PluginConfig>{
   plugin::PluginConfig c;
   for(std::size_t s=0;s<h.bands.size();++s){const auto b=mpc::BandBinding::decode({},h.bands[s]);if(!b)return {};c.bands[s]=*b;}
   mpc::applyStructural(c.advanced,mpc::structuralFrom(h.adv));
   if(!mpc::applyPageHost(c,h.pages)||!mpc::applyDynamicHost(c,h.dynamics)||!mpc::applyExtraHost2(c,h.extras,h.extras2)||
      !mpc::applyLimiterHost(c,h.limiter)||!mpc::applyAdvLive(c,h.adv)||!mpc::applyAutoGain(c,h.adv,fs,-3))return {};
   mpc::applyDynamicStereoLinks(c,h.dynamicStereoLinks);
   return c;
  };
  const auto base=reader.snapshot();
  const auto baseConfig=configure(base);CHECK(baseConfig);
  std::size_t covered=0;
  for(const int i:inputs){
   const auto& p=params[std::size_t(i)];const float before=sdk[std::size_t(i)];
   const int adv=i-mpc::advBase;const bool advanced=adv>=0&&adv<mpc::AdvCount;
   if(i==mpc::outDeltaIndex)continue;   // transient audition switch, not encoded back in state
   if(advanced&&(mpc::advFields[adv].role=='D'||mpc::advFields[adv].role=='X'))continue;   // readouts and momentary switches have no setting
   int slot=0;while(slot<24&&i!=mpc::slotHostIndex(std::size_t(slot),mpc::CutSlopeFine)&&i!=mpc::slotHostIndex(std::size_t(slot),mpc::CutMode))++slot;
   const int type=slot<24?mpc::bandHostIndex(std::size_t(slot),int(plugin::BandParameter::Type)):-1;
   auto from=base;auto fromConfig=baseConfig;
   const float oldType=type<0?0.f:sdk[std::size_t(type)];
   if(type>=0){sdk[std::size_t(type)]=3.f/9.f;changes.mark(type);reader.update(changes,read);from=reader.snapshot();fromConfig=configure(from);CHECK(fromConfig);}   // only a cut has a slope
   const bool stepped=p.kind!=mpc::HostParam::Kind::Float||p.id.find("_enabled")!=std::string::npos||p.id=="STEREO_swap"||p.id=="OUTPUT_bypass"||p.id=="OUTPUT_polarity";
   const float next=p.id.find("filterType")!=std::string::npos?7.f/9.f:p.id.find("placement")!=std::string::npos?.75f:stepped?(before>=.5f?0.f:1.f):before>.6f?.3125f:.8125f;
   sdk[std::size_t(i)]=next;changes.mark(i);reader.update(changes,read);
   const auto config=configure(reader.snapshot());
   if(!config){std::cerr<<p.id<<" was refused\n";return 1;}
   if(advanced&&(mpc::advFields[adv].role=='S'||adv==mpc::OutAutoGain||adv==mpc::OutAutoGainMode)){
    // Structural settings keep the requested value; Auto Gain acts through the output gain it computes. The mode works while Auto Gain is on.
    bool acts=mpc::structuralOf(config->advanced)!=mpc::structuralOf(fromConfig->advanced)||config->output.autoGainDb!=fromConfig->output.autoGainDb;
    if(adv==mpc::OutAutoGainMode){
     auto one=from,two=reader.snapshot();one.adv[mpc::OutAutoGain]=two.adv[mpc::OutAutoGain]=1.f;
     const auto a=configure(one),b=configure(two);
     acts=a&&b&&a->output.autoGainDb!=b->output.autoGainDb;
    }
    if(!acts){std::cerr<<p.id<<" changes nothing\n";return 1;}
   }else{
    auto back=from;mpc::encodeState(*config,back);
    const auto moved=mpc::HostControlChanges::differences(from,back);
    if(moved.size()!=1||moved[0].index!=i||std::abs(moved[0].requested-next)>1e-5f){
     std::cerr<<p.id<<" written as "<<next<<" came back as";for(const auto& m:moved)std::cerr<<' '<<params[std::size_t(m.index)].id<<'='<<m.requested;std::cerr<<'\n';return 1;
    }
   }
   ++covered;
   sdk[std::size_t(i)]=before;changes.mark(i);
   if(type>=0){sdk[std::size_t(type)]=oldType;changes.mark(type);}
   reader.update(changes,read);
  }
  CHECK(covered==24*(mpc::BandBinding::NormalizedBand{}.size()+mpc::dynamicFieldCount+mpc::extraFieldCount+mpc::SlotCount+1)+(mpc::pageHostCount-mpc::dynamicFieldCount)+std::size(mpc::limiterHostFields)+std::size_t(std::count_if(std::begin(mpc::advFields),std::end(mpc::advFields),[](const auto& f){return f.role=='L'||f.role=='S';})));
 }
 // The index constants used by the plugin and the skins agree with the table.
 CHECK(params[0].id=="reserved"&&params[0].kind==mpc::HostParam::Kind::Bool);
 CHECK(params[mpc::bandHostIndex(0,0)].id=="b1_frequencyHz"&&params[mpc::bandHostIndex(23,0)].id=="b24_frequencyHz");
 CHECK(params[mpc::pageHostBase].id==std::string(mpc::pageHostFields[0].tab)+"_"+std::string(mpc::pageHostFields[0].key));
 CHECK(params[mpc::pageHostBase+mpc::pageHostCount].id=="selected_band");
 CHECK(params[mpc::dynamicHostIndex(1,0)].id.rfind("d2_",0)==0);
 CHECK(params[mpc::dynamicProxyBase].id=="selected_dynamic_thresholdDb");
 CHECK(params[mpc::limiterHostBase].id=="limiter_enabled");
 CHECK(mpc::actionHostBase==367&&std::size_t(mpc::actionHostBase)==std::size_t(mpc::limiterHostBase)+mpc::LimiterHostValues{}.size());
 CHECK(mpc::hostParamCount==503&&mpc::hostParamTotal==663&&params.size()==std::size_t(mpc::completeHostParamTotal)&&mpc::completeHostParamTotal==830);
 CHECK(params[mpc::outDeltaIndex].id=="out_delta"&&params[mpc::dynamicStereoLinkProxyIndex].id=="selected_dynamic_stereoLink");
 CHECK(params[mpc::dynamicStereoLinkIndex(0)].id=="d1_stereoLink"&&params[mpc::dynamicStereoLinkIndex(23)].id=="d24_stereoLink");
 CHECK(params[mpc::advBase].id=="out_gainScale"&&params[mpc::advProxyBase].id=="selected_cutSlopeFine"&&params[mpc::slotHostIndex(23,mpc::ScLpf)].id=="d24_lpf");
 CHECK(params[mpc::slotProxyIndex(mpc::FlatTiltSlope)].id=="selected_flatTiltSlope"&&params[mpc::slotHostIndex(0,mpc::FlatTiltSlope)].id=="b1_flatTiltSlope"&&params[mpc::slotHostIndex(23,mpc::FlatTiltSlope)].id=="b24_flatTiltSlope");
 CHECK(params[mpc::listGateIndex(1)].id=="view_list_1"&&params[mpc::listGateIndex(24)].id=="view_list_24"&&params[mpc::listGateIndex(1)].choices.size()==3);
 CHECK(params[mpc::listRowBase].id=="view_list_row_1"&&params[mpc::listPrevIndex].id=="view_list_prev"&&params[mpc::listPageIndex].id=="view_list_page"&&params[mpc::listPageIndex].choices.size()==mpc::listPages);
 CHECK(mpc::listGateIndex(1)==682&&!mpc::hostParamAutomatable("view_list_1")&&!mpc::hostParamAutomatable("view_list_row_1"));
 CHECK(params[mpc::pageViewBase+mpc::ViewToolbar].id=="view_toolbar"&&params[mpc::pageViewBase+mpc::ViewOutput].id=="view_output");
 CHECK(params[mpc::qLinkBase].id=="q_eq_1"&&params[mpc::v1ExtBase-1].id=="q_output_16"&&params[mpc::completeHostParamTotal-1].id=="act_view_fit"&&!mpc::hostParamAutomatable("q_eq_1"));
 CHECK(!mpc::hostParamAutomatable("out_delta")&&!mpc::hostParamAutomatable("selected_dynamic_stereoLink")&&mpc::hostParamAutomatable("d1_stereoLink"));
 // UI-only, reserved, proxy, momentary action and readout parameters must not be marked automatable.
 {
  const auto isAuto=[&](std::string_view id){return mpc::hostParamAutomatable(id);};
  CHECK(!isAuto("reserved")&&!isAuto("overlay_instance")&&!isAuto("view_list")&&!isAuto("view_range")&&!isAuto("chip_page"));
  CHECK(!isAuto("act_undo")&&!isAuto("act_band_delete")&&!isAuto("selected_band")&&!isAuto("selected_frequencyHz")&&!isAuto("selected_solo"));
  for(const char* id:{"phase_mode","phase_quality","out_character","out_oversampling","spectral_enabled","spectral_fft","limiter_lookaheadMs","stereo_link"})CHECK(!isAuto(id));
  CHECK(isAuto("spectral_thresholdDb")&&isAuto("limiter_thresholdDb")&&isAuto("out_gainScale")&&isAuto("d2_ratio"));
  CHECK(!isAuto("adv_state")&&!isAuto("adv_latencyTotal")&&!isAuto("out_autoGainDb")&&!isAuto("out_autoGainCapture")&&!isAuto("sidechain_listen")&&!isAuto("spectral_delta"));
  CHECK(!isAuto("match_capture_source")&&!isAuto("match_apply")&&!isAuto("match_clear"));
  CHECK(isAuto("b1_frequencyHz")&&isAuto("b1_gainDb")&&isAuto("out_gainScale")&&isAuto("limiter_thresholdDb")&&isAuto("match_amount"));
 }
 {
  {
   // Undo groups: a run of writes to the same control is one group; a pause, another control or an undo starts the next.
   using Clock=mpc::EditGestures::Clock;using namespace std::chrono_literals;
   mpc::EditGestures gestures;Clock::time_point now{1h};
   const auto edit=[&](std::vector<int> changed){const auto g=gestures.group(changed,now);gestures.accepted(changed,now);return g;};
   const auto first=edit({5});CHECK(first>>63);
   for(int i=0;i<100;++i){now+=5ms;CHECK(edit({5})==first);}
   now+=400ms;CHECK(edit({5})==first);
   const auto second=edit({5,9});CHECK(second!=first);
   now+=5ms;CHECK(edit({5})==second&&edit({9})==second);
   now+=501ms;const auto third=edit({9});CHECK(third!=second);
   gestures.close();CHECK(edit({9})!=third);
   mpc::HostSnapshot accepted{},requested{};
   requested.bands[3][1]=.5f;requested.adv[mpc::AdvState]=1.f;requested.adv[mpc::PhaseMode]=1.f;
   const auto differences=mpc::HostControlChanges::differences(accepted,requested);
   CHECK(differences.size()==2&&differences[0].index==mpc::bandHostIndex(3,1)&&differences[0].accepted==0.f&&differences[0].requested==.5f&&differences[1].index==mpc::advIndex(mpc::PhaseMode));
   const auto rest=mpc::HostControlChanges::without(accepted,requested,std::array{mpc::bandHostIndex(3,1)});
   CHECK(mpc::HostControlChanges::differences(accepted,rest).size()==1&&rest.bands[3][1]==0.f&&rest.adv[mpc::PhaseMode]==requested.adv[mpc::PhaseMode]);
   requested=accepted;requested.adv[mpc::PhaseQuality]=1.f;CHECK(mpc::HostControlChanges::differences(accepted,requested).empty());   // taps without effect
  }
  {
   // The graph opens for what leaves it, holds still under a finger and goes back when everything fits again.
   using namespace std::chrono_literals;mpc::GraphRange g;mpc::GraphRange::Clock::time_point t{1h};
   const auto shows=[&](double db,double chosen,double reach,mpc::GraphRange::Touch touch,std::chrono::milliseconds later=0ms){g.update(chosen,reach,touch,t+=later);return g.target()==db;};
   CHECK(shows(12,12,5,{})&&g.step()==12);
   CHECK(shows(33,12,30,{false,true})&&g.step()>12&&g.step()<33);for(int i=0;i<30;++i)g.step();CHECK(g.step()==33);
   for(int i=0;i<30;++i)CHECK(shows(33,12,8,{false,true},100ms));   // the finger is still on the dial
   CHECK(shows(33,12,8,{},600ms)&&shows(12,12,8,{},200ms));
   CHECK(shows(12,12,20,{true})&&shows(30,12,20,{})&&shows(30,12,11.5,{})&&shows(18,12,11.5,{},1s));
   CHECK(shows(18,12,5,{false,false,true})&&shows(18,12,5,{false,false,true},3s)&&shows(12,12,5,{false,false,true},3s));
   CHECK(shows(30,30,5,{})&&shows(6,6,5,{})&&shows(12,6,7,{}));
   g.fit(2);CHECK(g.target()==6);
  }
  {
   // A drag on the host's dials writes continuous controls, a tap buttons and lists; a touch on the graph writes neither.
   using Touch=mpc::HostFinger::Event;using namespace std::chrono_literals;
   mpc::HostFinger finger;const std::chrono::steady_clock::time_point t{1h};
   CHECK(!finger.writes(false,t));
   finger.note(Touch::Down,300,600,false,t);CHECK(finger.onDial()&&!finger.onGraph()&&finger.writes(false,t+10ms)&&!finger.writes(true,t+10ms)&&finger.downBefore(t+1ms)&&!finger.downBefore(t-1ms));
   finger.note(Touch::Move,302,601,false,t+20ms);CHECK(!finger.writes(true,t+20ms));
   finger.note(Touch::Move,300,590,false,t+40ms);finger.note(Touch::Up,300,580,false,t+90ms);CHECK(finger.writes(true,t+500ms)&&!finger.writes(true,t+600ms));
   finger.note(Touch::Down,300,300,true,t+2s);finger.note(Touch::Move,340,300,true,t+2s);CHECK(!finger.onDial()&&finger.onGraph()&&!finger.writes(true,t+2s)&&!finger.writes(false,t+2s));
   finger.note(Touch::Down,300,600,false,t+3s);CHECK(!finger.writes(true,t+3s));
   mpc::AliasWrites own;own.mark(65);CHECK(own.marked(65)&&!own.marked(64));own.clear(65);CHECK(!own.marked(65));
   // Many values are told in small portions, each once.
   std::vector<int> told;const auto tell=[&](int i){told.push_back(i);};
   for(const int i:{3,4,40,41,700})own.mark(i);
   own.take(tell,3);CHECK((told==std::vector<int>{3,4,40})&&own.marked(41)&&own.marked(700)&&!own.marked(40));
   own.take(tell,3);CHECK((told==std::vector<int>{3,4,40,41,700}));own.take(tell,3);CHECK(told.size()==5);
  }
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
 {std::string value;CHECK(mpc::hostValueText(mpc::slotProxyIndex(mpc::FlatTiltSlope),2.5f,48000,value)&&value=="+2.5 dB/oct"&&mpc::hostValueText(mpc::slotHostIndex(7,mpc::FlatTiltSlope),-2.5f,48000,value)&&value=="-2.5 dB/oct");}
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
  mpc::encodeState(c,snap);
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
  const auto a=mpc::hostAddBand(bank);CHECK(a&&*a==0&&!mpc::hostVacant(bank,0)&&mpc::hostVacant(bank,1));
  const auto d=mpc::hostDuplicateBand(bank,0);CHECK(d&&*d==1&&bank.bands[1]==bank.bands[0]);
  const auto sp=mpc::hostSplitBand(bank,0,false);CHECK(sp&&*sp==2);
  const auto left=mpc::BandBinding::decode(dsp::BandConfig{},bank.bands[0]),right=mpc::BandBinding::decode(dsp::BandConfig{},bank.bands[2]);
  CHECK(left&&right&&left->placement==dsp::Placement::Left&&right->placement==dsp::Placement::Right);
  CHECK(!mpc::hostSplitBand(bank,0,false));   // no longer a stereo band
  CHECK(mpc::hostEraseBand(bank,2)&&mpc::hostVacant(bank,2));
  for(std::size_t s=0;s<24;++s)mpc::hostAddBand(bank);
  CHECK(!mpc::hostAddBand(bank));   // every slot occupied
 }
 // Sketch fills free slots only: static and dynamic bands stay, and a bank without enough free slots is refused.
 {
  mpc::HostBank bank;
  for(std::size_t s=0;s<bank.bands.size();++s)mpc::hostSetFactory(bank,s,mpc::hostFactory(s));
  CHECK(mpc::hostAddBand(bank)==std::size_t(0));
  bank.dynamics[2][mpc::dynamicFieldCount-1]=1;
  CHECK(mpc::hostVacancies(bank)==bank.bands.size()-2);
  std::vector<dsp::BandConfig> fit(2);fit[0].gain=6;fit[1].gain=-3;
  const auto sketch=mpc::hostSketchBank(bank,fit,50);
  CHECK(sketch&&sketch->slots==((1u<<1)|(1u<<3))&&sketch->first==1);
  CHECK(sketch->bank.bands[0]==bank.bands[0]&&sketch->bank.bands[2]==bank.bands[2]&&sketch->bank.dynamics[2]==bank.dynamics[2]);
  const auto band=mpc::BandBinding::decode(dsp::BandConfig{},sketch->bank.bands[1]);
  CHECK(band&&band->enabled&&std::abs(band->gain-12)<1e-4);   // the gain scale of 50 % halves it again
  CHECK(!mpc::hostSketchBank(bank,{})&&!mpc::hostSketchBank(bank,fit,0));
  while(mpc::hostVacancies(bank)>1)CHECK(mpc::hostAddBand(bank));
  CHECK(!mpc::hostSketchBank(bank,fit));
 }
 // The curve a sketch is compared with is the one the bands give together.
 {
  plugin::PluginConfig c;dsp::BandConfig b;b.frequency=1000;b.gain=6;c.bands[0]=b;b.gain=4;b.placement=dsp::Placement::Left;c.bands[1]=b;
  const auto both=mpc::staticResponseDb(c,48000,1000),none=mpc::staticResponseDb({},48000,1000);
  CHECK(none&&std::abs(*none)<1e-9&&both&&std::abs(*both-(6+10*std::log10((std::pow(10.,.4)+1)/2)))<1e-6);
 }
 // Every factory program is a valid bank without delay whose names fit the selector.
 {
  mpc::HostSnapshot factory;
  for(std::size_t s=0;s<factory.bands.size();++s){const auto f=mpc::hostFactory(s);factory.bands[s]=f.band;factory.dynamics[s]=f.dynamic;factory.extras[s]=f.extra;factory.extras2[s]=f.extra2;}
  CHECK(mpc::programCount()>=10&&mpc::programByName("Init")==0&&mpc::programByName("none")<0);
  for(std::size_t n=0;n<mpc::programCount();++n){
   const auto& program=mpc::factoryPrograms()[n];
   CHECK(std::strlen(program.name)<=23&&mpc::programByName(program.name)==int(n));
   const auto snap=mpc::programSnapshot(program,factory);
   for(std::size_t s=0;s<snap.bands.size();++s){
    const mpc::HostBank bank{snap.bands,snap.dynamics,snap.extras,snap.extras2};
    CHECK(mpc::hostVacant(bank,s)==(s>=program.count));
    if(s>=program.count)continue;
    const auto& wanted=program.bands[s];
    auto band=mpc::BandBinding::decode(dsp::BandConfig{},snap.bands[s]);CHECK(band);
    CHECK(band->type==wanted.type&&band->placement==wanted.placement&&std::abs(band->frequency/wanted.frequency-1)<1e-4&&std::abs(band->gain-wanted.gain)<1e-4&&band->enabled);
    CHECK((snap.dynamics[s][mpc::dynamicFieldCount-1]>=.5f)==(wanted.rangeDb!=0));
    using namespace dsp::dynamic_parameters;
    if(wanted.rangeDb!=0)CHECK(std::abs(rangeMin+snap.dynamics[s][1]*(rangeMax-rangeMin)-wanted.rangeDb)<1e-4);
   }
  }
 }
 // Graph-view block (HostView.h): ids, kinds, defaults and index helpers agree.
 {
  using mpc::HostParam;
  CHECK(mpc::viewHostBase==663&&mpc::viewHostTotal==682);
  // A list in the host's popup: the page's markers go and come back, a chosen row asks for one closing tap.
  {
   mpc::ChoiceListSession list;
   CHECK(!list.open()&&!list.takeTap()&&list.list()==0);
   list.opened(3);
   CHECK(list.open()&&list.list()==3&&!list.takeTap());
   list.screenShown(0);CHECK(list.open());    // the page is still seen before the popup comes up
   list.screenShown(-1);list.screenShown(-1);CHECK(list.open());
   list.chosen();CHECK(list.takeTap()&&!list.takeTap()&&list.open());
   list.chosen();list.screenShown(0);         // closed by hand before the tap: no tap may be left for the next popup of the host
   CHECK(!list.open()&&!list.takeTap()&&list.list()==3);
   list.chosen();CHECK(!list.takeTap());
   list.opened(1);list.screenShown(-2);CHECK(!list.open());   // another instance
   list.opened(2);list.poll(1000);list.poll(1000+mpc::listGuardMs-1);CHECK(list.open());
   list.poll(1000+mpc::listGuardMs);CHECK(!list.open());      // the popup never came
   list.opened(2);list.poll(5000);list.screenShown(-1);list.poll(60000);CHECK(list.open());
   list.chosen();list.opened(4);CHECK(list.list()==4&&!list.takeTap());
   list.reset();CHECK(!list.open());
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
  // Choices and switches read as on the pages, for the numbered parameters and the aliases of the selected band.
  for(const int first:{mpc::bandHostIndex(0,0),mpc::bandHostIndex(23,0),int(mpc::pageHostBase+mpc::pageHostCount)+1}){
   CHECK(mpc::hostValueText(first+3,0.f,fs,t)&&t=="Off"&&mpc::hostValueText(first+3,1.f,fs,t)&&t=="On");
   CHECK(mpc::hostValueText(first+4,3.f/9.f,fs,t)&&t=="Low Cut"&&mpc::hostValueText(first+4,1.f,fs,t)&&t=="Flat Tilt");
   CHECK(mpc::hostValueText(first+5,0.f,fs,t)&&t=="Stereo"&&mpc::hostValueText(first+5,.75f,fs,t)&&t=="Mid");
  }
  for(const std::size_t slot:{0,23})CHECK(mpc::hostValueText(mpc::dynamicHostIndex(slot,6),1.f,fs,t)&&t=="On"&&mpc::hostValueText(mpc::dynamicHostIndex(slot,6),0.f,fs,t)&&t=="Off");
  CHECK(!mpc::hostValueText(mpc::limiterHostBase,.5f,fs,t));
  CHECK(mpc::hostValueText(mpc::limiterHostBase+6,.5f,fs,t)&&t=="50 %");
  // Every numeric control with a unit shows it, whatever text path it takes.
  for(const auto& p:params)if((p.kind==mpc::HostParam::Kind::Float||p.kind==mpc::HostParam::Kind::Int)&&!p.unit.empty()){
   CHECK(mpc::unitValueText(p.def,p.unit,p.decimals,p.min<0,t)&&(t.find(p.unit)!=std::string::npos));
  }
  const auto textOf=[&](const char* id,float v){for(std::size_t i=0;i<params.size();++i){const auto& p=params[i];if(p.id==id&&(mpc::hostValueText(int(i),v,fs,t)||mpc::unitValueText(v,p.unit,p.decimals,p.min<0,t)))return t;}return std::string{};};
  CHECK(textOf("limiter_thresholdDb",-6)=="-6.0 dB"&&textOf("limiter_releaseMs",100)=="100 ms"&&textOf("out_gainScale",50)=="50 %");
  CHECK(textOf("selected_dynamic_hpf",20)=="Off"&&textOf("d24_hpf",20)=="Off"&&textOf("selected_dynamic_hpf",21)=="21.0 Hz"&&textOf("selected_dynamic_lpf",20000)=="Off"&&textOf("d24_lpf",20000)=="Off"&&textOf("d24_cutMode",0)!="Off"&&textOf("selected_dynamic_lpf",12000)=="12.00 kHz"&&textOf("spectral_tilt",-.01f)=="+0.0 dB/oct");
  CHECK(textOf("adv_latency",914)=="914 smp"&&textOf("adv_latency_ms",20.73f)=="20.73 ms"&&textOf("analyzer_smoothing",80)=="80 ms");
  // The selected-band dynamic aliases carry physical values: the same text as the backing value, never read as a 0..1 position.
  for(int f=0;f+1<int(mpc::dynamicFieldCount);++f)for(float n:{0.f,.25f,.5f,1.f}){
   const auto& alias=params[std::size_t(mpc::dynamicProxyBase+f)];std::string backing;
   CHECK(mpc::hostValueText(mpc::dynamicHostIndex(0,f),n,fs,backing));
   CHECK(mpc::hostValueText(mpc::dynamicProxyBase+f,mpc::plainOf(mpc::AdvKind::Float,alias.min,alias.max,0,alias.curve,n),fs,t)&&t==backing);
  }
  // Short times and low ratios have most of the travel: one Q-Link step (1/128) from the usual values is a small one.
  const auto step=[&](const char* id,float at){
   for(const auto& p:params)if(p.id==id)return mpc::plainOf(mpc::AdvKind::Float,p.min,p.max,0,p.curve,mpc::normOf(mpc::AdvKind::Float,p.min,p.max,0,p.curve,at)+1.f/128)-at;
   return 1e9f;
  };
  CHECK(step("selected_dynamic_attackMs",1)<.1f&&step("selected_dynamic_attackMs",10)<1&&step("selected_dynamic_releaseMs",100)<8&&step("selected_dynamic_ratio",1.5f)<.06f);
  CHECK(step("limiter_releaseMs",100)<8&&step("spectral_attackMs",10)<1&&step("spectral_releaseMs",80)<7);
  CHECK(textOf("selected_dynamic_attackMs",1.25f)=="1.2 ms"&&textOf("selected_dynamic_releaseMs",250)=="250 ms"&&textOf("spectral_releaseMs",1500)=="1.50 s");
  // A stored frequency means the same at every rate; the text shows what the engine can run.
  CHECK(mpc::hostValueText(mpc::bandHostIndex(0,0),mpc::hostFactory(23).band[0],44100,t)&&t=="18.00 kHz"&&mpc::hostValueText(mpc::bandHostIndex(0,0),1.f,96000,t)&&t=="30.00 kHz");
  CHECK(mpc::hostValueText(mpc::dynamicProxyBase+1,0.f,fs,t)&&t=="+0.0 dB");
  const int stereoBase=int(mpc::pageHostBase)+int(mpc::dynamicFieldCount);   // width, balance, mid, side, swap, input, output, bypass, polarity
  CHECK(mpc::hostValueText(stereoBase,1.f,fs,t)&&t.find('%')!=std::string::npos);
  CHECK(mpc::hostValueText(stereoBase+1,.5f,fs,t)&&t=="C");
  CHECK(mpc::hostValueText(stereoBase+1,1.f,fs,t)&&t=="R 100");
  CHECK(mpc::hostValueText(stereoBase+2,.5f,fs,t)&&t.find(" dB")!=std::string::npos);
  CHECK(mpc::hostValueText(stereoBase+6,.5f,fs,t)&&t.find(" dB")!=std::string::npos);
  for(const int f:{4,7,8})CHECK(mpc::hostValueText(stereoBase+f,0.f,fs,t)&&t=="Off"&&mpc::hostValueText(stereoBase+f,1.f,fs,t)&&t=="On");   // swap, bypass, polarity
 }
 if(locked.size()!=params.size()){
  std::cerr<<"params.lock has "<<locked.size()<<" keys, the table "<<params.size()<<": write it again with `test_MPCHostParams --print`\n";return 1;
 }
 return 0;
}

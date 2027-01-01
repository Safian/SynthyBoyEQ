// Drive the native module through the SDK ABI. This verifies host writes and
// notifications, not the physical touchscreen's delivery of repeated taps.
#include <mpc_vst2_abi.h>
#include <SDKAdapter/ChoiceListTargets.h>
#include <SDKAdapter/HostParams.h>
#include <SDKAdapter/HostView.h>
#include <SDKAdapter/HostActions.h>
#include <SDKAdapter/HostAdvanced.h>
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/QLinks.h>
#include <SDKAdapter/FactoryPrograms.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <dlfcn.h>
#include <functional>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace {
using namespace synthyboy::mpc;
using namespace std::chrono_literals;
constexpr int block=128;
std::atomic<int> workerFault{0};   // the module's control worker throws once when this is set
constexpr int undo=actionHostBase+ActUndo,redo=actionHostBase+ActRedo;
constexpr int deleteBand=actionHostBase+ActBandDelete;
std::atomic<int> deleteAcks{0};
constexpr int listen=advIndex(SidechainListen),capture=advIndex(OutAutoGainCapture);
constexpr int firstSlope=slotHostIndex(0,FlatTiltSlope),lastSlope=slotHostIndex(synthyboy::dsp::eq_parameters::capacity-1,FlatTiltSlope);
constexpr auto outputGainField=[]{
 for(std::size_t i=0;i<pageHostCount;++i)
  if(pageHostFields[i].tab=="OUTPUT"&&pageHostFields[i].key=="outputGainDb")return int(i);
 return -1;
}();
static_assert(outputGainField>=0);
constexpr int outputGain=int(pageHostBase)+outputGainField;
std::array<std::atomic<int>,2> historyAcks{};
constexpr int captureSource=183,captureReference=184,generate=185,apply=189,clear=190;
std::array<std::atomic<int>,clear-captureSource+1> acknowledgements{};
constexpr int selection=int(pageHostBase+pageHostCount);
constexpr int sixthType=bandHostIndex(5,int(synthyboy::plugin::BandParameter::Type));
constexpr int sixthFreq=bandHostIndex(5,int(synthyboy::plugin::BandParameter::Frequency));
std::atomic<bool> transportKnown{false};   // the host reports a stopped transport
std::atomic<bool> transportPlays{false};    // the host reports a running transport
std::atomic<float> publishedType{-1.f},publishedFreq{-1.f};

// Edit signals the module sent for each parameter: 1 begin, 2 first value after it, 3 end, one decimal digit each.
std::array<std::atomic<int>,completeHostParamTotal> edits{};
std::array<std::atomic<float>,completeHostParamTotal> reported{};   // last value the module reported

VstIntPtr host(AEffect* p,VstInt32 op,VstInt32 index,VstIntPtr,void*,float value){
 if(index>=0&&index<completeHostParamTotal){
  if(op==audioMasterBeginEdit||op==audioMasterEndEdit||(op==audioMasterAutomate&&edits[index]%10==1))
   edits[index]=edits[index]*10+(op==audioMasterBeginEdit?1:op==audioMasterAutomate?2:3);
  if(op==audioMasterAutomate)reported[index]=value;
 }
 if(op==audioMasterAutomate&&(index==sixthType||index==sixthFreq)){
  p->setParameter(p,index,value);
  if(index==sixthType)publishedType=value;
  else publishedFreq=value;
 }
 if(op==audioMasterAutomate&&index>=undo&&index<=redo&&value==0)++historyAcks[index-undo];
 if(op==audioMasterAutomate&&index==deleteBand&&value==0)++deleteAcks;
 if(op==audioMasterAutomate&&index>=captureSource&&index<=clear&&value==0)++acknowledgements[index-captureSource];
 if(op==audioMasterGetTime&&transportPlays){
  static VstTimeInfo playing=[]{VstTimeInfo t{};t.sampleRate=44100;t.tempo=120;t.flags=kVstTransportPlaying;return t;}();
  return reinterpret_cast<VstIntPtr>(&playing);
 }
 if(op==audioMasterGetTime&&transportKnown){
  static VstTimeInfo stopped=[]{VstTimeInfo t{};t.sampleRate=44100;t.tempo=120;return t;}();
  return reinterpret_cast<VstIntPtr>(&stopped);
 }
 return op==audioMasterVersion?2400:0;
}

// The SDK delivers state resets at process time. Keep audio moving during
// every wait so the worker can complete the reset handshake.
float processBlock(AEffect& p,float input=0){
 float channels[4][block]{};
 std::fill_n(channels[0],block,input);
 std::fill_n(channels[1],block,input);
 float* buffers[]={channels[0],channels[1],channels[2],channels[3]};
 p.processReplacing(&p,buffers,buffers+2,block);
 std::this_thread::sleep_for(3ms);
 return channels[2][block-1];
}

bool selectedEditsRepaintStableSlot(AEffect& p){
 const int filterType=int(synthyboy::plugin::BandParameter::Type);
 const int frequency=int(synthyboy::plugin::BandParameter::Frequency);
 const int frequencyProxy=selection+1+frequency;
 const auto firstType=p.getParameter(&p,bandHostIndex(0,filterType));
 const auto firstFreq=p.getParameter(&p,bandHostIndex(0,frequency));
 constexpr float sixthStart=.61f,detent=1.f/128.f;
 p.setParameter(&p,sixthType,0.f);
 p.setParameter(&p,sixthFreq,sixthStart);
 p.setParameter(&p,selection,5.f/float(synthyboy::dsp::eq_parameters::capacity-1));
 // Start the first Q-Link step at the newly selected band's value.
 const float beforeDetent=p.getParameter(&p,frequencyProxy);
 if(beforeDetent!=sixthStart){
  std::fprintf(stderr,"Frequency proxy did not follow band selection before the first Q-Link step\n");
  return false;
 }
 publishedType=-1.f;
 publishedFreq=-1.f;
 constexpr float shelf=1.f/9.f;
 const float adjusted=beforeDetent+detent;
 p.setParameter(&p,selection+1+filterType,shelf);
 p.setParameter(&p,frequencyProxy,adjusted);
 // Both repaint targets must still refer to the edited slot after focus moves.
 p.setParameter(&p,selection,0.f);
 const auto published=[adjusted] {return publishedType.load()==shelf&&publishedFreq.load()==adjusted;};
 for(int i=0;i<100&&!published();++i)processBlock(p);
 if(!published())std::fprintf(stderr,"Selected-band edits did not publish the numbered controls\n");
 return published()&&p.getParameter(&p,frequencyProxy)==firstFreq&&
        p.getParameter(&p,bandHostIndex(0,filterType))==firstType&&
        p.getParameter(&p,bandHostIndex(0,frequency))==firstFreq;
}

// The MPC records an edit made through a selected-band alias only when the numbered parameter gets begin, value and end.
bool aliasEditsAreRecordable(AEffect& p){
 constexpr std::size_t slot=5;
 const std::array<std::array<int,2>,6> pairs{{
  {selection+1+int(synthyboy::plugin::BandParameter::Type),sixthType},
  {selection+1+int(synthyboy::plugin::BandParameter::Gain),bandHostIndex(slot,int(synthyboy::plugin::BandParameter::Gain))},
  {dynamicProxyBase,dynamicHostIndex(slot,0)},
  {extraProxyBase+int(extraFieldCount)-1,extraHostIndex(slot,extraFieldCount-1)},
  {slotProxyIndex(SlotIndex(0)),slotHostIndex(slot,SlotIndex(0))},
  {slotProxyIndex(FlatTiltSlope),slotHostIndex(slot,FlatTiltSlope)}}};
 const auto run=[&](std::chrono::milliseconds time){const auto end=std::chrono::steady_clock::now()+time;while(std::chrono::steady_clock::now()<end)processBlock(p);};
 p.setParameter(&p,selection,float(slot)/float(synthyboy::dsp::eq_parameters::capacity-1));
 run(400ms);
 for(auto& e:edits)e=0;
 for(const auto& [alias,target]:pairs)p.setParameter(&p,alias,p.getParameter(&p,alias)>.5f?0.f:1.f);
 run(600ms);
 for(const auto& [alias,target]:pairs)if(edits[target]!=123||p.getParameter(&p,target)!=p.getParameter(&p,alias)){
  std::fprintf(stderr,"Edit of parameter %d through %d gave the signals %d, expected 123\n",target,alias,edits[target].load());return false;
 }
 // Automation writes the numbered parameter; the data wheel steps the alias from the last value the host was told.
 for(const auto& [alias,target]:pairs)reported[alias]=-1.f;
 for(const auto& [alias,target]:pairs)p.setParameter(&p,target,p.getParameter(&p,target)>.5f?0.f:1.f);
 run(100ms);
 for(const auto& [alias,target]:pairs)if(reported[alias]!=p.getParameter(&p,target)){
  std::fprintf(stderr,"Direct write of parameter %d left the host's copy of %d stale\n",target,alias);return false;
 }
 // The controls of the pages are bound to the aliases, so the host is told the values of a newly selected band.
 for(const auto band:{slot-1,slot}){
  std::array<float,pairs.size()> before{};
  for(std::size_t i=0;i<pairs.size();++i){before[i]=p.getParameter(&p,pairs[i][0]);reported[pairs[i][0]]=before[i];}
  p.setParameter(&p,selection,float(band)/float(synthyboy::dsp::eq_parameters::capacity-1));
  run(100ms);
  bool other=false;
  for(std::size_t i=0;i<pairs.size();++i){
   const auto now=p.getParameter(&p,pairs[i][0]);other|=now!=before[i];
   if(reported[pairs[i][0]]!=now){std::fprintf(stderr,"The host was not told alias %d of the newly selected band\n",pairs[i][0]);return false;}
  }
  if(!other){std::fprintf(stderr,"The two bands of the selection test have the same values\n");return false;}
 }
 // A saved state that is loaded back, and the direct write of a numbered parameter, are no edits of the module.
 void* data=nullptr;const auto size=p.dispatcher(&p,effGetChunk,0,0,&data,0);
 if(size<=0||!data)return false;
 const std::vector<char> saved(static_cast<char*>(data),static_cast<char*>(data)+size);
 for(const auto& [alias,target]:pairs)p.setParameter(&p,target,p.getParameter(&p,target)>.5f?0.f:1.f);
 run(100ms);
 for(auto& e:edits)e=0;
 if(!p.dispatcher(&p,effSetChunk,0,size,const_cast<char*>(saved.data()),0))return false;
 run(400ms);
 for(std::size_t i=0;i<edits.size();++i)if(edits[i]!=0){std::fprintf(stderr,"Loading a state reported an edit of parameter %zu\n",i);return false;}
 return true;
}

// The EQ page hides Q for Flat Tilt and the tilt slope for every other type, but the data wheel and the Q-Links can still
// write their aliases. Such a write changes no band, is no recordable edit, and the host gets the unchanged value back.
bool unusedValuesStay(AEffect& p){
 using Field=synthyboy::plugin::BandParameter;
 constexpr std::size_t slot=5;
 constexpr float flatTilt=1.f,bell=0.f;
 constexpr int typeAlias=selection+1+int(Field::Type);
 const std::array<int,2> q{selection+1+int(Field::Q),bandHostIndex(slot,int(Field::Q))},slope{slotProxyIndex(FlatTiltSlope),slotHostIndex(slot,FlatTiltSlope)};
 const auto run=[&](std::chrono::milliseconds time){const auto end=std::chrono::steady_clock::now()+time;while(std::chrono::steady_clock::now()<end)processBlock(p);};
 p.setParameter(&p,selection,float(slot)/float(synthyboy::dsp::eq_parameters::capacity-1));
 for(const auto& [type,unused,used]:{std::tuple{flatTilt,q,slope},std::tuple{bell,slope,q}}){
  p.setParameter(&p,typeAlias,type);
  run(400ms);
  const float kept=p.getParameter(&p,unused[1]),other=kept>.5f?.25f:.75f,wanted=p.getParameter(&p,used[1])>.5f?.25f:.75f;
  for(const int index:{unused[0],unused[1],used[1]})edits[index]=0;
  reported[unused[0]]=-1.f;
  p.setParameter(&p,unused[0],other);
  p.setParameter(&p,used[0],wanted);
  run(400ms);
  if(p.getParameter(&p,unused[1])!=kept||p.getParameter(&p,unused[0])!=kept||edits[unused[1]]!=0||reported[unused[0]]!=kept||
     p.getParameter(&p,used[1])!=wanted||edits[used[1]]!=123){
   std::fprintf(stderr,"Type %g: hidden value %g became %g, alias %g, reported %g; shown value %g (expected %g), signals %d\n",type,kept,
    p.getParameter(&p,unused[1]),p.getParameter(&p,unused[0]),reported[unused[0]].load(),p.getParameter(&p,used[1]),wanted,edits[used[1]].load());
   return false;
  }
 }
 return true;
}

// The keys of the lists as the skin's popup writes them (HostView.h): a field opens its list at the page of its choice, a row applies one choice as a
// recorded edit, and every key is back at 0 for the host at once.
bool listsApplyTheirRows(AEffect& p,const std::array<int,completeHostParamTotal>& counts){
 const auto run=[&](std::chrono::milliseconds time){const auto end=std::chrono::steady_clock::now()+time;while(std::chrono::steady_clock::now()<end)processBlock(p);};
 const auto press=[&](int key){reported[key]=-1.f;p.setParameter(&p,key,1.f);return p.getParameter(&p,key)==0.f;};
 const auto page=[&]{return int(std::lround(p.getParameter(&p,listPageIndex)*(listPages-1)));};
 int rows=0;
 p.setParameter(&p,selection,5.f/float(synthyboy::dsp::eq_parameters::capacity-1));
 for(int k=1;k<=choiceListCount;++k){
  const int target=choiceListTargets[k-1],count=choiceListCounts[k-1],gate=listGateIndex(k),lastPage=(count-1)/listRows;
  const auto fail=[&](const char* what,int choice){std::fprintf(stderr,"List %d, choice %d: %s (value %g, page %d, signals %d)\n",k,choice,what,p.getParameter(&p,target),page(),edits[target].load());return false;};
  if(counts[target]!=count||counts[gate]!=3)return fail("the skin has other choices",count);
  p.setParameter(&p,target,1.f);run(20ms);
  if(!press(gate)||page()!=lastPage)return fail("did not open at its choice",count-1);
  for(int i=0;i<listPages;++i)press(listNextIndex);
  if(page()!=lastPage)return fail("turned past the last page",count-1);
  if(count%listRows&&(!press(listRowBase+count%listRows)||p.getParameter(&p,target)!=1.f))return fail("a row behind the last choice did something",count);
  for(int i=0;i<listPages;++i)press(listPrevIndex);
  if(page()!=0||p.getParameter(&p,target)!=1.f)return fail("did not turn back to the first page",0);
  for(int choice=0;choice<count;++choice,++rows){
   if(choice%listRows==0&&choice&&!press(listNextIndex))return fail("the page button stuck",choice);
   const int row=listRowBase+choice%listRows;const float wanted=float(choice)/float(count-1);
   if(!press(row)||std::abs(p.getParameter(&p,target)-wanted)>1e-5f)return fail("the row did not apply it",choice);
   if(choice==0||choice==count-1){
    run(40ms);
    if(reported[row]!=0.f||reported[gate]!=0.f||std::abs(reported[target]-wanted)>1e-5f)return fail("the host was not told",choice);
   }
  }
  run(300ms);edits[target]=0;
  if(!press(listRowBase+(count-1)%listRows))return fail("the row stuck",count-1);   // the current choice again
  run(40ms);
  if(edits[target]!=0)return fail("the current choice was reported as an edit",count-1);
  press(listRowBase);run(350ms);
  const bool recorded=p.dispatcher(&p,effCanBeAutomated,target,0,nullptr,0)==0||edits[target]==123;
  if(!recorded)return fail("a choice is no recorded edit",lastPage*listRows);
 }
 std::printf("%d lists, %d rows passed\n",choiceListCount,rows);
 return true;
}

// The hardware knobs (QLinks.h): each one shows and turns the control that stands at its place in the shown view.
bool knobsFollowTheView(AEffect& p){
 constexpr int types=10,bands=int(synthyboy::dsp::eq_parameters::capacity);
 constexpr int qGain=int(synthyboy::plugin::BandParameter::Gain),qQ=int(synthyboy::plugin::BandParameter::Q),qType=int(synthyboy::plugin::BandParameter::Type);
 const auto knob=[](int tab,int number){return qLinkBase+tab*qLinksPerTab+number-1;};
 const auto wait=[&]{for(int i=0;i<30;++i)processBlock(p);};
 const auto read=[&](VstInt32 opcode,int index){char t[256]{};p.dispatcher(&p,opcode,index,0,t,0);return std::string(t);};
 bool ok=true;
 const auto check=[&](bool good,const char* what){if(!good){std::fprintf(stderr,"Q-Links: %s\n",what);ok=false;}};
 const auto shows=[&](int q,int target){
  const bool same=p.getParameter(&p,q)==p.getParameter(&p,target)&&read(effGetParamName,q)==qLinkTitle(read(effGetParamName,target))&&
   read(effGetParamLabel,q)==read(effGetParamLabel,target)&&read(effGetParamDisplay,q)==read(effGetParamDisplay,target)&&!read(effGetParamName,q).empty();
  if(!same)std::fprintf(stderr,"Parameter %d (\"%s\" \"%s\" %g) does not show %d (\"%s\" \"%s\" %g)\n",q,read(effGetParamName,q).c_str(),read(effGetParamDisplay,q).c_str(),p.getParameter(&p,q),
   target,read(effGetParamName,target).c_str(),read(effGetParamDisplay,target).c_str(),p.getParameter(&p,target));
  return same;
 };
 p.setParameter(&p,selection,2.f/(bands-1));p.setParameter(&p,bandHostIndex(2,qType),0.f);p.setParameter(&p,bandHostIndex(2,qGain),.4f);wait();
 // Continuous: the edit is recorded on the numbered parameter, as one of the dial.
 check(shows(knob(0,1),selection)&&shows(knob(0,3),selection+1+qGain)&&reported[knob(0,1)]==2.f/(bands-1)&&reported[knob(0,3)]==.4f,"the host was not told Band and Gain");
 edits[bandHostIndex(2,qGain)]=0;
 for(int i=1;i<=8;++i)p.setParameter(&p,knob(0,3),.4f+float(i)/128.f);
 for(int i=0;i<200;++i)processBlock(p);
 check(p.getParameter(&p,bandHostIndex(2,qGain))==.4f+8.f/128.f&&edits[bandHostIndex(2,qGain)]==123&&shows(knob(0,3),selection+1+qGain),"Gain does not follow its knob");
 // The type decides between Q and Tilt Slope, and whether there is a Slope.
 check(shows(knob(0,4),selection+1+qQ)&&shows(knob(0,6),slotProxyIndex(CutSlopeFine)),"a bell has Q and Slope");
 p.setParameter(&p,selection+1+qType,5.f/(types-1));wait();
 // The titles leave out the section of the page, and no two knobs of a page read the same.
 check(read(effGetParamName,knob(0,1))=="Band"&&read(effGetParamName,knob(1,1))=="Threshold"&&read(effGetParamName,knob(4,7))=="Release","a title names the section of its page");
 for(int tab=0;tab<qLinkCount/qLinksPerTab;++tab){
  std::set<std::string> titles;
  for(int number=1;number<=qLinksPerTab;++number)if(const auto title=read(effGetParamName,knob(tab,number));!title.empty())check(titles.insert(title).second,title.c_str());
 }
 const int multi=viewHostBase+ViewMulti,on=selection+1+int(synthyboy::plugin::BandParameter::Enabled);
 check(shows(knob(0,6),multi),"a notch has no Slope, its knob takes Multi Select");
 p.setParameter(&p,selection+1+qType,0.f);wait();
 const float q=p.getParameter(&p,bandHostIndex(2,qQ));
 p.setParameter(&p,selection+1+qType,1.f);wait();
 check(shows(knob(0,4),slotProxyIndex(FlatTiltSlope)),"a Flat Tilt has the slope at the place of Q");
 p.setParameter(&p,knob(0,4),.75f);wait();
 check(p.getParameter(&p,slotHostIndex(2,FlatTiltSlope))==.75f&&p.getParameter(&p,bandHostIndex(2,qQ))==q,"the slope knob wrote something else");
 p.setParameter(&p,selection+1+qType,3.f/(types-1));wait();
 check(shows(knob(0,6),slotProxyIndex(CutSlopeFine)),"a Low Cut has its Slope");
 // Stepped: one band per six increments of 1/128, fast or slow, in both directions, and no way past the ends.
 const auto turn=[&](int index,int increments,bool slow){
  float at=p.getParameter(&p,index);
  for(int i=0;i<std::abs(increments);++i){
   if(slow){processBlock(p);processBlock(p);processBlock(p);at=p.getParameter(&p,index);}
   at=std::clamp(at+(increments>0?1.f:-1.f)/128.f,0.f,1.f);p.setParameter(&p,index,at);
  }
  wait();
 };
 // A switch: to the right is on, to the left is off, and turning on past the end changes nothing.
 p.setParameter(&p,on,0.f);wait();
 check(shows(knob(0,11),on)&&read(effGetParamName,knob(0,11))=="Band On"&&read(effGetParamName,knob(1,14))=="Dynamic On","the switches have no knob");
 for(const int side:{1,1,-1,-1}){turn(knob(0,11),side*8,true);check(p.getParameter(&p,on)==(side>0?1.f:0.f),"a switch does not follow its knob");}
 p.setParameter(&p,on,1.f);wait();
 const auto band=[&]{return int(std::lround(p.getParameter(&p,selection)*(bands-1)));};
 for(const bool slow:{false,true}){
  p.setParameter(&p,selection,10.f/(bands-1));wait();
  turn(knob(0,1),5,slow);check(band()==10,"five increments moved the band");
  turn(knob(0,1),1,slow);check(band()==11,"six increments are one band");
  turn(knob(0,1),12,slow);check(band()==13,"twelve increments are two bands");
  turn(knob(0,1),-6,slow);check(band()==12,"six increments back are one band");
 }
 p.setParameter(&p,selection,float(bands-2)/(bands-1));wait();
 turn(knob(0,1),40,true);check(band()==bands-1,"the last band is the end");
 turn(knob(0,1),-6,true);check(band()==bands-2,"the last band cannot be left");
 // A knob in motion while its target changes: the way it had already gone is no turn of the new target.
 p.setParameter(&p,viewIndex(ViewScaleRoot),6.f/11);p.setParameter(&p,viewIndex(ViewRange),2.f/3);wait();
 p.setParameter(&p,pageViewBase+ViewToolbar,1.f);
 for(int i=1;i<=5;++i){p.setParameter(&p,knob(0,13),2.f/3+float(i)/128.f);wait();}
 check(shows(knob(0,13),viewIndex(ViewScaleRoot))&&p.getParameter(&p,viewIndex(ViewScaleRoot))==6.f/11&&p.getParameter(&p,viewIndex(ViewRange))==2.f/3,"a new target jumped");
 p.setParameter(&p,pageViewBase+ViewToolbar,0.f);
 // The two halves of a page.
 constexpr int mode=extraProxyBase;
 p.setParameter(&p,pageViewBase+ViewDynamic,0.f);wait();check(shows(knob(1,1),dynamicProxyBase)&&shows(knob(1,9),mode),"Dynamic EQ");
 p.setParameter(&p,pageViewBase+ViewDynamic,1.f);wait();check(shows(knob(1,1),advIndex(SpectralThreshold))&&shows(knob(1,9),advIndex(SpectralAutoTiming))&&shows(knob(1,7),advIndex(SpectralLow))&&shows(knob(1,8),advIndex(SpectralHigh)),"Spectral Dynamics");
 const float before=p.getParameter(&p,dynamicProxyBase);
 turn(knob(1,9),6,false);p.setParameter(&p,knob(1,1),.3f);wait();
 check(p.getParameter(&p,advIndex(SpectralAutoTiming))==1.f&&p.getParameter(&p,advIndex(SpectralThreshold))==.3f&&p.getParameter(&p,dynamicProxyBase)==before&&p.getParameter(&p,mode)==0.f,"a knob of the hidden view was turned");
 // A stored value of a knob means nothing.
 void* data=nullptr;const auto size=p.dispatcher(&p,effGetChunk,0,0,&data,0);
 if(size<=0||!data)return false;
 const std::vector<char> saved(static_cast<char*>(data),static_cast<char*>(data)+size);
 p.setParameter(&p,advIndex(SpectralThreshold),.9f);wait();
 p.dispatcher(&p,effSetChunk,0,size,const_cast<char*>(saved.data()),0);wait();wait();
 check(p.getParameter(&p,advIndex(SpectralThreshold))==.3f&&shows(knob(1,1),advIndex(SpectralThreshold)),"a loaded project and its knobs differ");
 if(ok)std::printf("Q-Links follow the band, the filter type and the view\n");
 return ok;
}

bool audioMatches(AEffect& p,float gainDb);
// The user can change the buffer size in the MPC preferences; the host then prepares the effect again.
bool blockSizeKeepsState(AEffect& p){
 const auto prepare=[&](int size){p.dispatcher(&p,effMainsChanged,0,0,nullptr,0);p.dispatcher(&p,effSetSampleRate,0,0,nullptr,44100);p.dispatcher(&p,effSetBlockSize,0,size,nullptr,0);p.dispatcher(&p,effMainsChanged,0,1,nullptr,0);};
 const auto delay=p.initialDelay;const float initial=p.getParameter(&p,outputGain),lowered=initial*.8f;
 const float loweredDb=float(synthyboy::dsp::output_parameters::outputGainMin+lowered*(synthyboy::dsp::output_parameters::outputGainMax-synthyboy::dsp::output_parameters::outputGainMin));
 p.setParameter(&p,outputGain,lowered);
 std::vector<float> before;for(int i=0;i<pageHostBase;++i)before.push_back(p.getParameter(&p,i));
 for(const int size:{512,block}){
  prepare(size);
  for(int i=0;i<int(before.size());++i)if(p.getParameter(&p,i)!=before[std::size_t(i)]){std::fprintf(stderr,"Block size %d changed parameter %d\n",size,i);return false;}
  if(p.initialDelay!=delay||p.getParameter(&p,outputGain)!=lowered||!audioMatches(p,loweredDb)){std::fprintf(stderr,"Block size %d lost the state\n",size);return false;}
 }
 p.setParameter(&p,outputGain,initial);
 if(!audioMatches(p,0))return false;
 const auto apart=std::chrono::steady_clock::now()+600ms;   // the next gain edit is an Undo step of its own
 while(std::chrono::steady_clock::now()<apart)processBlock(p);
 return true;
}

bool audioMatches(AEffect& p,float gainDb){
 const float expected=.125f*std::pow(10.f,gainDb/20.f);
 const auto deadline=std::chrono::steady_clock::now()+2s;
 do{
  if(std::abs(processBlock(p,.125f)-expected)<1e-4f)return true;
 }while(std::chrono::steady_clock::now()<deadline);
 std::fprintf(stderr,"Output gain %g dB never reached audio: got %g, expected %g\n",gainDb,processBlock(p,.125f),expected);
 return false;
}

bool historyAction(AEffect& p,int cmd,float expected,float gainDb){
 auto& ack=historyAcks[cmd-undo];
 const auto previous=ack.load();
 p.setParameter(&p,cmd,1.f);
 const auto deadline=std::chrono::steady_clock::now()+2s;
 while(ack.load()==previous&&std::chrono::steady_clock::now()<deadline)processBlock(p);
 return ack.load()==previous+1&&p.getParameter(&p,cmd)==0&&p.getParameter(&p,outputGain)==expected&&audioMatches(p,gainDb);
}

// A tap can press and release within one control tick: the action still runs, once per press.
bool shortTaps(AEffect& p,int cmd,int taps,float expected){
 const auto previous=historyAcks[cmd-undo].load();
 for(int i=0;i<taps;++i){p.setParameter(&p,cmd,1.f);p.setParameter(&p,cmd,0.f);}
 const auto deadline=std::chrono::steady_clock::now()+2s;
 while(historyAcks[cmd-undo].load()<previous+taps&&std::chrono::steady_clock::now()<deadline)processBlock(p);
 for(int i=0;i<8;++i)processBlock(p);
 if(historyAcks[cmd-undo].load()==previous+taps&&p.getParameter(&p,outputGain)==expected)return true;
 std::fprintf(stderr,"%d short taps of action %d: %d acknowledged, output gain %g, expected %g\n",taps,cmd,historyAcks[cmd-undo].load()-previous,double(p.getParameter(&p,outputGain)),double(expected));
 return false;
}
// Dynamics on band 1 with a Bell in the middle: its detector is silent for the constant test input.
void silentDetector(AEffect& p){
 using Field=synthyboy::plugin::BandParameter;
 p.setParameter(&p,bandHostIndex(0,int(Field::Type)),0.f);p.setParameter(&p,bandHostIndex(0,int(Field::Frequency)),.5f);
 p.setParameter(&p,dynamicHostIndex(0,6),1.f);
 const auto apart=std::chrono::steady_clock::now()+600ms;   // the next edit is an Undo step of its own
 while(std::chrono::steady_clock::now()<apart)processBlock(p,.125f);
}
bool clearListenWithGainEdit(AEffect& p,float initial,float boosted){
 // Bypassed dynamics have no detector signal: Listen goes off by itself and the sound stays.
 p.setParameter(&p,listen,1);
 for(int i=0;i<200&&p.getParameter(&p,listen)!=0;++i)processBlock(p,.125f);
 if(p.getParameter(&p,listen)!=0||!audioMatches(p,6)){std::fprintf(stderr,"Listen on bypassed dynamics did not go off\n");return false;}
 silentDetector(p);
 p.setParameter(&p,listen,1);
 for(int i=0;i<32;++i)processBlock(p,.125f);
 if(std::abs(processBlock(p,.125f))>1e-4f){
  std::fprintf(stderr,"Sidechain Listen did not select the silent detector\n");
  return false;
 }
 p.setParameter(&p,outputGain,initial);
 p.setParameter(&p,listen,0);
 if(!audioMatches(p,0)){
  std::fprintf(stderr,"Sidechain Listen did not clear during a live gain edit\n");
  return false;
 }
 p.setParameter(&p,outputGain,boosted);
 return audioMatches(p,6);
}
bool measuredImpulseLatency(AEffect& p){
 const int delay=p.initialDelay;
 if(delay<0||delay>44100)return false;
 int found=-1;
 for(int first=0;first<=delay+block;first+=block){
  float channels[4][block]{};
  float* buffers[]={channels[0],channels[1],channels[2],channels[3]};
  if(first==0)channels[0][0]=channels[1][0]=.125f;
  p.processReplacing(&p,buffers,buffers+2,block);
  for(int i=0;i<block;++i)if(std::abs(channels[2][i])>1e-5f){
   if(found>=0||std::abs(channels[2][i]-.125f)>1e-5f||channels[2][i]!=channels[3][i])return false;
   found=first+i;
  }
 }
 if(found!=delay)std::fprintf(stderr,"Host latency %d samples, impulse at %d\n",delay,found);
 return found==delay;
}

bool restoredActionIsInert(AEffect& p){
 constexpr int enabled=bandHostIndex(0,std::size_t(synthyboy::plugin::BandParameter::Enabled));
 p.setParameter(&p,enabled,1.f);
 for(int i=0;i<32;++i)processBlock(p);
 const auto before=deleteAcks.load();
 {
  constexpr char id[]="act_band_delete";
  std::vector<unsigned char> chunk={'M','P','C','P',2,0,0,0,1,0,0,0,sizeof id-1};
  chunk.insert(chunk.end(),id,id+sizeof id-1);
  chunk.insert(chunk.end(),{0,0,128,63,0,0,128,63,0,0,0,0}); // plain and normalized true, empty SDK trailer
  // Deliberately hold processing between the dispatcher and SDK reset. The
  // worker is running while no audio callback can initiate the reset.
  if(!p.dispatcher(&p,effSetChunk,0,chunk.size(),chunk.data(),0)||
     p.getParameter(&p,deleteBand)!=0)return false;
  std::this_thread::sleep_for(30ms);
  if(p.getParameter(&p,enabled)!=1.f||deleteAcks.load()!=before)return false;
  for(int i=0;i<32;++i)processBlock(p);
  if(p.getParameter(&p,enabled)!=1.f||deleteAcks.load()!=before)return false;
 }
 p.setParameter(&p,enabled,0);
 return true;
}

bool exerciseState(AEffect& p){
 for(int i=0;i<32;++i)processBlock(p);
 if(!measuredImpulseLatency(p)){std::fprintf(stderr,"SDK impulse latency check failed\n");return false;}
 const float initial=p.getParameter(&p,outputGain);
 synthyboy::plugin::PluginConfig config;
 config.output.outputGainDb=6;
 const auto sixDb=PageBinding::readConfig(config,"OutputProcessing","outputGainDb");
 if(!sixDb){std::fprintf(stderr,"No Output Gain binding\n");return false;}
 const float boosted=float(*sixDb);
 p.setParameter(&p,outputGain,boosted);
 if(!audioMatches(p,6)||!historyAction(p,undo,initial,0)||!historyAction(p,redo,boosted,6)){
  std::fprintf(stderr,"Host pulse did not restore desired and applied gain\n");
  return false;
 }
 // One dial turn is one Undo step, although every detent is committed on its own.
 std::this_thread::sleep_for(600ms);
 for(int i=1;i<=20;++i){p.setParameter(&p,outputGain,boosted+(initial-boosted)*float(i)/20.f);for(int k=0;k<8;++k)processBlock(p,.125f);}
 if(!audioMatches(p,0)||!historyAction(p,undo,boosted,6)){
  std::fprintf(stderr,"Undo did not take back a whole dial turn\n");
  return false;
 }
 if(!shortTaps(p,undo,1,initial)||!shortTaps(p,redo,2,initial)||!shortTaps(p,undo,1,boosted))return false;
 if(!clearListenWithGainEdit(p,initial,boosted))return false;
 // Capture a known persisted gain and transient flags in a real SDK chunk.
 // State loading is asynchronous because the worker must quiesce at audio boundaries.
 p.setParameter(&p,listen,1.f);
 p.setParameter(&p,capture,1.f);
 void* data=nullptr;
 const auto tiltUp=slotNorm(FlatTiltSlope,3.f),tiltDown=slotNorm(FlatTiltSlope,-3.f);
 p.setParameter(&p,firstSlope,tiltUp);
 p.setParameter(&p,lastSlope,tiltDown);
 const auto size=p.dispatcher(&p,effGetChunk,0,0,&data,0);
 if(size<=0||!data)return false;
 const auto* start=static_cast<const unsigned char*>(data);
 std::vector<unsigned char> chunk(start,start+size);
 p.setParameter(&p,listen,0);
 p.setParameter(&p,capture,0);
 p.setParameter(&p,outputGain,initial);
 p.setParameter(&p,firstSlope,tiltDown);
 p.setParameter(&p,lastSlope,tiltUp);
 if(!audioMatches(p,0))return false;
 std::array<unsigned char,12> invalid{};
 if(p.dispatcher(&p,effSetChunk,0,invalid.size(),invalid.data(),0)||
    p.getParameter(&p,outputGain)!=initial)return false;
 // The old SDK accepted the valid prefix before reporting a truncated tail.
 if(chunk.size()<64||p.dispatcher(&p,effSetChunk,0,chunk.size()-64,chunk.data(),0)||
    p.getParameter(&p,outputGain)!=initial||p.getParameter(&p,firstSlope)!=tiltDown||
    p.getParameter(&p,lastSlope)!=tiltUp){
  std::fprintf(stderr,"Truncated SDK chunk changed a persisted parameter\n");
  return false;
 }
 const bool restored=p.dispatcher(&p,effSetChunk,0,chunk.size(),chunk.data(),0)!=0;
 for(int i=0;i<150;++i)processBlock(p);
 if(!restored||p.getParameter(&p,listen)!=0||p.getParameter(&p,capture)!=0||
    p.getParameter(&p,outputGain)!=boosted||p.getParameter(&p,firstSlope)!=tiltUp||
    p.getParameter(&p,lastSlope)!=tiltDown||!audioMatches(p,6)){
  std::fprintf(stderr,"SDK chunk did not restore persisted gain and clear transient flags\n");
  return false;
 }
 // The next checks start from 0 dB and flat tilts.
 p.setParameter(&p,outputGain,initial);
 p.setParameter(&p,firstSlope,slotNorm(FlatTiltSlope,0.f));
 p.setParameter(&p,lastSlope,slotNorm(FlatTiltSlope,0.f));
 if(!audioMatches(p,0))return false;
 if(!restoredActionIsInert(p)){
  std::fprintf(stderr,"A serialized Delete Band pulse escaped into the live host bank\n");
  return false;
 }
 std::printf("SDK impulse latency, Undo/Redo, chunk restore, pre-reset action isolation, transient reset and truncation checks passed\n");
 return true;
}

bool reaches(AEffect& p,int index,float expected){
 // Up to ten seconds: on a Key 61 the designs of a phase mode take their time. It returns with the value.
 const auto start=std::chrono::steady_clock::now();
 while(std::chrono::steady_clock::now()-start<10s){processBlock(p,.125f);if(std::abs(p.getParameter(&p,index)-expected)<1e-6f)return true;}
 std::fprintf(stderr,"Parameter %d stayed at %g (expected %g)\n",index,p.getParameter(&p,index),expected);
 return false;
}

// A new phase mode changes the latency, so the plugin applies it only while the transport is stopped.
bool switchPhase(AEffect& p,float mode,const int previous,bool back){
 p.setParameter(&p,advIndex(PhaseMode),mode);
 transportKnown=true;
 for(int i=0;i<600&&(p.initialDelay==previous)!=back;++i)processBlock(p,.125f);
 transportKnown=false;
 return (p.initialDelay==previous)==back;
}

// Linear phase accepts every routing. An edit that no filter can realise is taken back, shown as Rejected, and must not
// block the edits after it.
bool phaseEditsNeverStick(AEffect& p){
 using Field=synthyboy::plugin::BandParameter;
 constexpr int slots=synthyboy::dsp::eq_parameters::capacity,state=advIndex(AdvState);
 const auto band=[](int slot,Field f){return bandHostIndex(std::size_t(slot),std::size_t(f));};
 const float initial=p.getParameter(&p,outputGain),lowered=initial*.75f;
 const float loweredDb=float(synthyboy::dsp::output_parameters::outputGainMin+lowered*(synthyboy::dsp::output_parameters::outputGainMax-synthyboy::dsp::output_parameters::outputGainMin));
 const auto delay=p.initialDelay;
 if(!switchPhase(p,1.f,delay,false)){std::fprintf(stderr,"Linear phase was not applied\n");return false;}
 // A flat bell: the test signal is DC, which the default first band (a low cut) would remove.
 p.setParameter(&p,band(0,Field::Type),0.f);p.setParameter(&p,band(0,Field::Gain),.5f);p.setParameter(&p,band(0,Field::Enabled),1.f);
 for(const float placement:{.25f,.75f,0.f}){   // Left, Mid, Stereo
  p.setParameter(&p,band(0,Field::Placement),placement);
  p.setParameter(&p,outputGain,lowered);
  if(!audioMatches(p,loweredDb)||p.getParameter(&p,band(0,Field::Placement))!=placement||p.getParameter(&p,state)!=0)return false;
  p.setParameter(&p,outputGain,initial);
  if(!audioMatches(p,0))return false;
 }
 // Resonant low shelves stacked on one frequency pass every range check but exceed what the convolver can hold.
 constexpr float shelf=1.f/9.f;
 for(int s=0;s<slots;++s){
  p.setParameter(&p,band(s,Field::Type),shelf);p.setParameter(&p,band(s,Field::Frequency),.9f);p.setParameter(&p,band(s,Field::Q),1.f);p.setParameter(&p,band(s,Field::Gain),1.f);
  p.setParameter(&p,band(s,Field::Enabled),1.f);
 }
 const auto asked=std::chrono::steady_clock::now();
 if(!reaches(p,state,1.f)){std::fprintf(stderr,"The impossible edit was not refused\n");return false;}
 std::printf("Impossible edit refused after %.2f s\n",std::chrono::duration<double>(std::chrono::steady_clock::now()-asked).count());
 bool takenBack=false;
 for(int s=0;s<slots;++s)takenBack=takenBack||p.getParameter(&p,band(s,Field::Enabled))==0||p.getParameter(&p,band(s,Field::Q))!=1.f||p.getParameter(&p,band(s,Field::Type))!=shelf;
 if(!takenBack){std::fprintf(stderr,"The refused values stayed in the host parameters\n");return false;}
 // Automation can write an impossible band and a valid control in the same block: only the band is taken back.
 const auto write=[&](int slot){for(const auto& [field,value]:{std::pair{Field::Type,shelf},{Field::Frequency,.9f},{Field::Q,1.f},{Field::Gain,1.f},{Field::Enabled,1.f}})p.setParameter(&p,band(slot,field),value);};
 for(int s=0;s<slots;++s)p.setParameter(&p,band(s,Field::Enabled),0);
 if(!reaches(p,state,0))return false;
 int refused=0;
 for(;refused<slots;++refused){
  write(refused);for(int i=0;i<60;++i)processBlock(p,.125f);
  if(p.getParameter(&p,state)==1.f)break;
 }
 if(refused==slots){std::fprintf(stderr,"No band of the stack was refused\n");return false;}
 for(int i=0;i<=20;++i){
  p.setParameter(&p,outputGain,initial+(lowered-initial)*float(i)/20.f);write(refused);
  for(int b=0;b<4;++b)processBlock(p,.125f);
 }
 if(!reaches(p,state,1.f))return false;
 for(int i=0;i<200;++i)processBlock(p,.125f);
 if(p.getParameter(&p,outputGain)!=lowered||p.getParameter(&p,band(refused,Field::Q))==1.f){
  std::fprintf(stderr,"A refused band took the output gain along: %g instead of %g (band Q %g)\n",p.getParameter(&p,outputGain),lowered,p.getParameter(&p,band(refused,Field::Q)));return false;
 }
 for(int s=0;s<slots;++s)p.setParameter(&p,band(s,Field::Enabled),0);
 p.setParameter(&p,outputGain,lowered);
 if(!audioMatches(p,loweredDb)||!reaches(p,state,0))return false;
 p.setParameter(&p,outputGain,initial);
 const bool restored=switchPhase(p,0,delay,true);
 std::printf("Linear phase routing edits and one refused edit passed\n");
 return restored&&audioMatches(p,0);
}

// An exception in the control worker: the monitor it had switched on is released, edits made while it is down are applied, history survives.
bool workerRecovers(AEffect& p){
#ifndef SYNTHYBOYEQ_TEST_FAULT
 std::puts("Worker recovery: left out, this plug-in has no fault to switch on");return true;
#endif
 constexpr int mono=actionHostBase+ActMono;
 const auto fail=[&]{workerFault=1;for(int i=0;i<400&&workerFault.load();++i)processBlock(p,.125f);return !workerFault.load();};
 const auto lost=[](const char* what){std::fprintf(stderr,"Worker recovery: %s\n",what);return false;};
 const auto right=[&](float expected){
  for(int i=0;i<600;++i){
   float c[4][block]{};std::fill_n(c[0],block,.125f);float* b[]={c[0],c[1],c[2],c[3]};
   p.processReplacing(&p,b,b+2,block);std::this_thread::sleep_for(3ms);
   if(std::abs(c[3][block-1]-expected)<1e-4f)return true;
  }
  return false;
 };
 const float initial=p.getParameter(&p,outputGain);
 const float lowered=initial*.75f,loweredDb=float(synthyboy::dsp::output_parameters::outputGainMin+lowered*(synthyboy::dsp::output_parameters::outputGainMax-synthyboy::dsp::output_parameters::outputGainMin));
 silentDetector(p);
 p.setParameter(&p,listen,1);
 for(int i=0;i<64;++i)processBlock(p,.125f);
 if(std::abs(processBlock(p,.125f))>1e-4f||!fail())return lost("sidechain listen was not silent or the fault was not taken");
 p.setParameter(&p,outputGain,lowered);
 if(!audioMatches(p,loweredDb)||p.getParameter(&p,listen)!=0)return lost("the edit made while it was down, or the released monitor");
 if(!historyAction(p,undo,initial,0))return lost("undo");
 if(!right(0)||!fail())return lost("right channel before mono");
 p.setParameter(&p,mono,1);
 if(!right(.0625f)){std::fprintf(stderr,"Mono pressed while the worker was down was lost\n");return false;}
 p.setParameter(&p,mono,0);
 if(!right(0)||!audioMatches(p,0))return lost("mono off");
 std::printf("Control worker recovery passed\n");
 return true;
}

// The band buttons of the EQ page through the module: Add, Delete, Split, Solo, Duplicate and Copy A/B, each with the audio it
// leaves behind. The test signal is DC, so a low shelf placed high in frequency applies its whole gain.
bool bandButtons(AEffect& p){
 using Field=synthyboy::plugin::BandParameter;
 constexpr int solo=actionHostBase+ActSolo,splitMode=actionHostBase+ActSplitMode,abSlot=actionHostBase+ActAbSlot;
 constexpr float shelf=1.f/9.f;
 const auto band=[](int slot,Field f){return bandHostIndex(std::size_t(slot),std::size_t(f));};
 const auto get=[&](int slot,Field f){return p.getParameter(&p,band(slot,f));};
 const auto select=[&](int slot){p.setParameter(&p,selection,float(slot)/float(synthyboy::dsp::eq_parameters::capacity-1));};
 const auto selected=[&]{return int(std::lround(p.getParameter(&p,selection)*float(synthyboy::dsp::eq_parameters::capacity-1)));};
 const auto lost=[](const char* what){std::fprintf(stderr,"Band buttons: %s\n",what);return false;};
 // Left and right gain in dB reach the output for left input .125 and right input .0625; silence is asked for with -200.
 const auto heard=[&](float leftDb,float rightDb){
  const auto level=[](float in,float db){return db<=-200?0.f:in*std::pow(10.f,db/20.f);};
  float c[4][block]{};
  for(int i=0;i<600;++i){
   std::fill_n(c[0],block,.125f);std::fill_n(c[1],block,.0625f);float* b[]={c[0],c[1],c[2],c[3]};
   p.processReplacing(&p,b,b+2,block);std::this_thread::sleep_for(3ms);
   if(std::abs(c[2][block-1]-level(.125f,leftDb))<2e-4f&&std::abs(c[3][block-1]-level(.0625f,rightDb))<2e-4f)return true;
  }
  std::fprintf(stderr,"heard %g / %g, expected %g / %g\n",c[2][block-1],c[3][block-1],level(.125f,leftDb),level(.0625f,rightDb));
  return false;
 };
 const auto press=[&](int action){
  const int index=actionHostBase+action;
  p.setParameter(&p,index,1.f);
  for(int i=0;i<600;++i){processBlock(p,.125f);if(p.getParameter(&p,index)==0){for(int k=0;k<8;++k)processBlock(p,.125f);return true;}}
  return false;
 };
 const auto apart=[&]{const auto until=std::chrono::steady_clock::now()+600ms;while(std::chrono::steady_clock::now()<until)processBlock(p,.125f);};
 const auto gainNorm=[](float db){synthyboy::dsp::BandConfig b;b.gain=db;return float(*BandBinding::read(b,Field::Gain));};
 const auto makeShelf=[&](int slot,float db){
  p.setParameter(&p,band(slot,Field::Type),shelf);p.setParameter(&p,band(slot,Field::Frequency),.9f);p.setParameter(&p,band(slot,Field::Gain),gainNorm(db));
 };
 if(!heard(0,0))return lost("the factory state is not flat");
 // Add takes the first free band, selects it and switches a Bell on.
 select(7);
 if(!press(ActBandAdd)||selected()!=0||get(0,Field::Enabled)!=1.f||get(0,Field::Type)!=0)return lost("Add");
 makeShelf(0,6);
 if(!heard(6,6))return lost("the added band is not heard");
 apart();
 if(!press(ActBandAdd)||selected()!=1||get(1,Field::Enabled)!=1.f)return lost("second Add");
 if(!press(ActUndo)||get(1,Field::Enabled)!=0||!heard(6,6))return lost("Undo of Add");
 if(selected()!=0)return lost("Undo of Add left an empty band selected");
 if(!press(ActRedo)||selected()!=1||!press(ActUndo)||selected()!=0)return lost("Redo of Add did not select the band");
 // Delete takes the band out of the sound and Undo brings it back.
 select(0);
 if(!press(ActBandDelete)||get(0,Field::Enabled)!=0||!heard(0,0))return lost("Delete");
 if(!press(ActUndo)||get(0,Field::Enabled)!=1.f||!heard(6,6))return lost("Undo of Delete");
 if(!press(ActRedo)||!heard(0,0)||!press(ActUndo)||!heard(6,6))return lost("Redo of Delete");
 // Split leaves the sound alone and gives each half its own channel; one Undo joins them again.
 for(const float mode:{0.f,1.f}){
  select(0);p.setParameter(&p,splitMode,mode);apart();
  if(!press(ActBandSplit)||selected()!=1)return lost("Split did not select the new band");
  if(get(0,Field::Placement)!=(mode==0?.25f:.75f)||get(1,Field::Placement)!=(mode==0?.5f:1.f))return lost("Split routing");
  if(!heard(6,6))return lost("Split changed the sound");
  if(mode==0){
   apart();p.setParameter(&p,band(1,Field::Gain),gainNorm(-6));
   if(!heard(6,-6)||!press(ActUndo)||!heard(6,6))return lost("the right half does not act on the right channel alone");
  }
  // A band that is already on one channel cannot be split: nothing changes and the button is free again.
  const float third=get(2,Field::Enabled);select(0);
  if(!press(ActBandSplit)||selected()!=0||get(2,Field::Enabled)!=third||!heard(6,6))return lost("a routed band was split");
  if(!press(ActUndo)||get(0,Field::Placement)!=0||get(1,Field::Enabled)!=0||!heard(6,6)||selected()!=0)return lost("Undo of Split");
 }
 // Solo plays the input in the region of the selected band, follows the selection and is refused on a switched-off band.
 select(0);apart();
 if(!press(ActBandDuplicate)||selected()!=1||!heard(12,12))return lost("Duplicate");
 p.setParameter(&p,band(1,Field::Type),0);p.setParameter(&p,band(1,Field::Frequency),.5f);   // a Bell passes no DC
 if(!heard(6,6))return lost("the duplicate as a Bell");
 p.setParameter(&p,solo,1);
 if(!heard(-200,-200))return lost("Solo of the Bell");
 select(0);
 if(!heard(0,0))return lost("Solo did not follow the selection");
 p.setParameter(&p,solo,0);
 if(!heard(6,6))return lost("Solo off");
 select(5);p.setParameter(&p,solo,1);
 if(!reaches(p,solo,0)||!heard(6,6))return lost("Solo on a switched-off band");
 // Copy stores the current state in the other slot; edits after it stay in A.
 select(0);
 if(!press(ActAbCopy))return lost("Copy");
 p.setParameter(&p,band(0,Field::Gain),gainNorm(-6));
 if(!heard(-6,-6))return lost("the edit after Copy");
 p.setParameter(&p,abSlot,1);
 if(!heard(6,6)||p.getParameter(&p,abSlot)!=1)return lost("B does not hold the copied state");
 p.setParameter(&p,abSlot,0);
 if(!heard(-6,-6))return lost("A lost its own edit");
 std::printf("Add, Delete, Split, Duplicate, Solo and Copy A/B passed with their audio\n");
 return true;
}

// Zoom buttons and band chip pages: their steps, end stops and the centring at 100 %.
bool viewButtons(AEffect& p){
 constexpr int zoom=viewIndex(ViewZoom),pan=viewIndex(ViewPan),page=viewIndex(ChipPage),last=synthyboy::dsp::eq_parameters::capacity-1;
 const auto press=[&](ViewParam a){p.setParameter(&p,viewIndex(a),1.f);const bool taken=reaches(p,viewIndex(a),0);for(int i=0;i<4;++i)processBlock(p);return taken;};
 const auto at=[&](const char* what,int index,float expected){
  if(std::abs(p.getParameter(&p,index)-expected)<1e-6f)return true;
  std::fprintf(stderr,"%s: parameter %d is %g, expected %g\n",what,index,p.getParameter(&p,index),expected);return false;
 };
 for(int i=0;i<32;++i)processBlock(p);   // resume schedules an initial reset
 for(int step=1;step<=7;++step)if(!press(ActZoomIn)||!at("Zoom in",zoom,float(std::min(step,6))/6.f))return false;
 p.setParameter(&p,pan,.2f);
 for(int step=5;step>=1;--step)if(!press(ActZoomOut)||!at("Zoom out",zoom,float(step)/6.f)||!at("Zoom out moved the view",pan,.2f))return false;
 if(!press(ActZoomOut)||!at("Zoom out",zoom,0)||!at("100 % is not centred",pan,.5f)||!press(ActZoomOut)||!at("Zoom out below 100 %",zoom,0))return false;
 // The page follows the selected band and stays when that band is on it already: bands 1 and 24 are on both pages.
 for(const auto& [band,expected]:{std::pair{1,0.f},{24,0.f},{19,1.f},{24,1.f},{1,1.f},{6,0.f}}){
  p.setParameter(&p,selection,float(band-1)/float(last));
  for(int i=0;i<16;++i)processBlock(p);
  if(!at("Chip page after a band change",page,expected))return false;
 }
 if(!press(ActChipNext)||!at("Next chip page",page,1)||!press(ActChipPrev)||!at("Previous chip page",page,0))return false;
 std::printf("Zoom buttons and chip pages passed\n");
 return true;
}

// The limiter adds delay only while it is on. Switched on during playback it waits (Pending); after STOP the delay is its own, the Undo
// history is still there, and Undo of the switch takes the delay away again.
bool stoppedLimiter(AEffect& p){
 constexpr int on=limiterHostBase,state=advIndex(AdvState);
 const auto lost=[](const char* what){std::fprintf(stderr,"Limiter delay: %s\n",what);transportPlays=transportKnown=false;return false;};
 synthyboy::dsp::LimiterConfig limiter;limiter.enabled=true;
 const int added=int(*synthyboy::dsp::LookaheadLimiter::latencyFor(44100,limiter));
 const auto run=[&](int blocks){for(int i=0;i<blocks;++i)processBlock(p,.125f);};
 const auto delayIs=[&](int delay){for(int i=0;i<600&&p.initialDelay!=delay;++i)processBlock(p,.125f);return p.initialDelay==delay&&reaches(p,state,0);};
 const auto press=[&](int cmd){
  const auto previous=historyAcks[cmd-undo].load();p.setParameter(&p,cmd,1.f);
  for(int i=0;i<600&&historyAcks[cmd-undo].load()==previous;++i)processBlock(p,.125f);
  return historyAcks[cmd-undo].load()==previous+1;
 };
 run(32);
 if(p.initialDelay!=0)return lost("the defaults report a delay");
 const float gain=p.getParameter(&p,outputGain),lowered=gain*.8f;
 p.setParameter(&p,outputGain,lowered);run(200);
 transportPlays=true;p.setParameter(&p,on,1.f);
 if(!reaches(p,state,.5f))return lost("no Pending during playback");
 run(200);
 if(p.initialDelay!=0||p.getParameter(&p,state)!=.5f)return lost("the delay changed during playback");
 transportPlays=false;transportKnown=true;
 if(!delayIs(added))return lost("not applied at STOP");
 if(!press(undo)||p.getParameter(&p,on)!=0||!delayIs(0))return lost("Undo of the switch");
 if(!press(undo)||p.getParameter(&p,outputGain)!=gain)return lost("the history did not survive the rebuild");
 if(!press(redo)||!press(redo)||p.getParameter(&p,on)!=1||!delayIs(added))return lost("Redo");
 p.setParameter(&p,on,0.f);
 if(!delayIs(0))return lost("still delayed after switching off");
 p.setParameter(&p,outputGain,gain);run(200);
 transportKnown=false;
 std::printf("Limiter delay %d applied at STOP and removed again, history kept\n",added);
 return true;
}

// Slopes off the 6 dB/oct grid and Brickwall need the linear phase filter. Asked for during playback they wait (Pending) and the delay
// stays; after STOP the filter that sounds has the reported delay, linear phase and the asked slope.
bool stoppedSlopes(AEffect& p){
 using Field=synthyboy::plugin::BandParameter;
 constexpr int phase=advIndex(PhaseMode),state=advIndex(AdvState),slope=slotHostIndex(0,CutSlopeFine),mode=slotHostIndex(0,CutMode);
 const auto lost=[](const char* what){std::fprintf(stderr,"Slopes after STOP: %s\n",what);transportPlays=transportKnown=false;return false;};
 const auto impulse=[&]{
  for(int i=0;i<80;++i)processBlock(p);
  std::vector<float> out;
  for(int b=0;b<=2*p.initialDelay/block+1;++b){
   float c[4][block]{};float* io[]={c[0],c[1],c[2],c[3]};
   if(b==0)c[0][0]=c[1][0]=1.f;
   p.processReplacing(&p,io,io+2,block);out.insert(out.end(),c[2],c[2]+block);
  }
  return out;
 };
 const auto level=[](const std::vector<float>& h,double hz){
  double re=0,im=0;for(std::size_t i=0;i<h.size();++i){const double w=2*3.14159265358979323846*hz*double(i)/44100;re+=h[i]*std::cos(w);im-=h[i]*std::sin(w);}
  return 10*std::log10(re*re+im*im+1e-30);
 };
 // Linear phase with exactly the reported delay: the response is a mirror image around that sample.
 const auto mirrored=[&](const std::vector<float>& h){
  const int centre=p.initialDelay;double worst=0;
  for(int k=1;k<=centre&&centre+k<int(h.size());++k)worst=std::max(worst,double(std::abs(h[centre-k]-h[centre+k])));
  const auto peak=std::max_element(h.begin(),h.end(),[](float a,float b){return std::abs(a)<std::abs(b);})-h.begin();
  if(worst>1e-5||peak!=centre)std::fprintf(stderr,"reported delay %d, peak at %d, asymmetry %g\n",centre,int(peak),worst);
  return worst<=1e-5&&peak==centre;
 };
 synthyboy::dsp::BandConfig cut;cut.frequency=4000;
 p.setParameter(&p,bandHostIndex(0,std::size_t(Field::Type)),3.f/9.f);
 p.setParameter(&p,bandHostIndex(0,std::size_t(Field::Frequency)),float(*BandBinding::read(cut,Field::Frequency)));
 p.setParameter(&p,bandHostIndex(0,std::size_t(Field::Enabled)),1.f);
 const int before=p.initialDelay;
 transportPlays=true;
 p.setParameter(&p,phase,1.f);p.setParameter(&p,slope,slotNorm(CutSlopeFine,2.f));   // 9 dB/oct
 if(!reaches(p,state,.5f))return lost("no Pending during playback");
 for(int i=0;i<200;++i)processBlock(p,.125f);
 if(p.initialDelay!=before||p.getParameter(&p,state)!=.5f)return lost("the filter changed during playback");
 transportPlays=false;transportKnown=true;
 for(int i=0;i<600&&p.initialDelay==before;++i)processBlock(p);
 if(p.initialDelay==before||!reaches(p,state,0))return lost("not applied at STOP");
 const auto fine=impulse();
 const double octave=level(fine,1000)-level(fine,500);
 if(!mirrored(fine)||std::abs(octave-9)>.5||std::abs(level(fine,16000))>.5){std::fprintf(stderr,"%g dB per octave, %g dB at 16 kHz\n",octave,level(fine,16000));return lost("9 dB/oct");}
 const int delay=p.initialDelay;
 p.setParameter(&p,mode,1.f);
 for(int i=0;i<200;++i)processBlock(p);
 const auto wall=impulse();
 if(!mirrored(wall)||p.initialDelay!=delay||p.getParameter(&p,state)!=0||level(wall,3000)>-60||std::abs(level(wall,5000))>.5){
  std::fprintf(stderr,"%g dB at 3 kHz, %g dB at 5 kHz\n",level(wall,3000),level(wall,5000));return lost("Brickwall");
 }
 transportKnown=false;
 std::printf("9 dB/oct and Brickwall after STOP: delay %d, %g dB per octave, %g dB at 3 kHz\n",delay,octave,level(wall,3000));
 return true;
}

// The delay that sounds is the delay the host is told, for every phase mode and with the stages that add delay. A bell on Left leaves
// Right a pure delay; bypassed, both sides are one. One line per setting: the largest phase left after the reported delay is taken off.
bool delaysMatchTheReport(AEffect& p){
 using Field=synthyboy::plugin::BandParameter;
 constexpr int state=advIndex(AdvState);
 const auto adv=[&](AdvIndex i,float plain){p.setParameter(&p,advIndex(i),advNorm(i,plain));};
 int bypass=-1;for(std::size_t i=0;i<pageHostCount;++i)if(pageHostFields[i].key=="bypass")bypass=int(pageHostBase+i);
 struct Response {double gainDb,phase;};   // gain at 1 kHz, largest phase in degrees from 50 Hz to 16 kHz
 constexpr double pi=3.14159265358979323846;
 const auto measure=[&]{
  std::array<std::vector<float>,2> h;const int quiet=p.initialDelay/block+16;
  for(int b=-quiet;b*block<2*p.initialDelay+8192;++b){
   float c[4][block]{};float* io[]={c[0],c[1],c[2],c[3]};if(b==0)c[0][0]=c[1][0]=.1f;
   p.processReplacing(&p,io,io+2,block);std::this_thread::sleep_for(500us);
   if(b>=0)for(int s=0;s<2;++s)h[s].insert(h[s].end(),c[2+s],c[2+s]+block);
  }
  std::array<Response,2> r{};
  for(int s=0;s<2;++s)for(const double hz:{50.,100.,200.,500.,1000.,2000.,5000.,10000.,16000.}){
   double re=0,im=0;const double w=2*pi*hz/44100;
   for(std::size_t i=0;i<h[s].size();++i){const double a=w*(double(i)-p.initialDelay);re+=h[s][i]*std::cos(a);im-=h[s][i]*std::sin(a);}
   if(hz==1000)r[s].gainDb=20*std::log10(std::hypot(re,im)/.1);
   r[s].phase=std::max(r[s].phase,std::abs(std::atan2(im,re))*180/pi);
  }
  return r;
 };
 synthyboy::dsp::BandConfig bell;bell.frequency=1000;bell.gain=6;
 for(const auto f:{Field::Type,Field::Frequency,Field::Gain})p.setParameter(&p,bandHostIndex(0,std::size_t(f)),float(*BandBinding::read(bell,f)));
 p.setParameter(&p,bandHostIndex(0,std::size_t(Field::Enabled)),1.f);
 p.setParameter(&p,bandHostIndex(0,std::size_t(Field::Placement)),.25f);   // Left
 adv(SpectralRange,0);   // the spectral stage runs and changes nothing
 transportPlays=false;transportKnown=true;
 struct Case {const char* name;float phase,quality;bool limiter;float fft;float character,oversampling;};   // fft < 0: spectral stage off
 double analog=0;bool good=true;   // phase of the bell without a phase mode
 for(const Case& c:std::initializer_list<Case>{
  {"Zero Latency",0,1,false,-1,0,0},{"Natural Phase",1,1,false,-1,0,0},{"Linear 1023",2,0,false,-1,0,0},{"Linear 4095",2,1,false,-1,0,0},
  {"Linear 8191",2,2,false,-1,0,0},{"Linear 16383",2,3,false,-1,0,0},{"Limiter",0,1,true,-1,0,0},{"Spectral 512",0,1,false,0,0,0},
  {"Spectral 2048",0,1,false,2,0,0},{"Spectral 8192",0,1,false,4,0,0},{"Subtle 2x",0,1,false,-1,1,1},{"Subtle 4x",0,1,false,-1,1,2},
  {"Natural, limiter, 2048",1,1,true,2,0,0},{"Linear 16383, all",2,3,true,4,1,2}}){
  adv(PhaseMode,c.phase);adv(PhaseQuality,c.quality);adv(SpectralEnabled,c.fft<0?0:1);if(c.fft>=0)adv(SpectralFft,c.fft);
  adv(OutCharacter,c.character);adv(OutOversampling,c.oversampling);p.setParameter(&p,limiterHostBase,c.limiter?1.f:0.f);
  for(int i=0;i<80;++i)processBlock(p);
  if(!reaches(p,state,0))return false;
  const int shown=int(std::lround(advPlain(AdvLatency,p.getParameter(&p,advIndex(AdvLatency)))));
  const auto on=measure();
  p.setParameter(&p,bypass,1.f);for(int i=0;i<30;++i)processBlock(p);
  const auto off=measure();
  p.setParameter(&p,bypass,0.f);
  std::printf("%-24s delay %5d shown %5d  left %6.3f dB %7.3f deg  right %6.3f dB %7.3f deg  bypass %6.3f dB %7.3f deg\n",
   c.name,p.initialDelay,shown,on[0].gainDb,on[0].phase,on[1].gainDb,on[1].phase,off[0].gainDb,std::max(off[0].phase,off[1].phase));
  std::fflush(stdout);
  if(c.phase==0&&!analog)analog=on[0].phase;
  // 0.01 degrees at 16 kHz is less than a ten-thousandth of a sample. Natural Phase follows the analog curve, the sections of Zero Latency
  // nearly do, and the character stage has a little phase of its own.
  const double expected=c.phase==2?0:analog,tolerance=c.character||c.phase==1?.1:.01;
  const bool right=shown==p.initialDelay&&on[1].phase<.01&&std::max(off[0].phase,off[1].phase)<.01&&std::abs(off[0].gainDb)<.001&&
   std::abs(on[0].phase-expected)<tolerance&&std::abs(on[0].gainDb-on[1].gainDb-6)<.05;
  if(!right)std::fprintf(stderr,"%s: the sound does not have the reported delay\n",c.name);
  good=good&&right;
 }
 transportKnown=false;
 return good;
}

// A phase mode is a step of the Undo history and part of an A/B setting. It sounds after STOP, where the output fades out and in, and
// the history outlives that rebuild and a new buffer size.
bool historyOutlivesRebuilds(AEffect& p){
 constexpr int phase=advIndex(PhaseMode),state=advIndex(AdvState),abSlot=actionHostBase+ActAbSlot,delay=2047;
 const auto lost=[](const char* what){std::fprintf(stderr,"History: %s\n",what);transportPlays=transportKnown=false;return false;};
 double angle=0;float last=0,step=0;
 const auto run=[&](int blocks){
  for(int b=0;b<blocks;++b){
   float c[4][block]{};float* io[]={c[0],c[1],c[2],c[3]};
   for(int i=0;i<block;++i){c[0][i]=c[1][i]=.25f*float(std::sin(angle));angle+=2*3.14159265358979323846*200/44100;}
   p.processReplacing(&p,io,io+2,block);std::this_thread::sleep_for(3ms);
   for(const float v:c[2]){step=std::max(step,std::abs(v-last));last=v;}
  }
 };
 const auto is=[&](int index,float value){for(int i=0;i<400;++i){run(1);if(std::abs(p.getParameter(&p,index)-value)<1e-6f)return true;}return false;};
 // The change of the delay must not click: the largest step between two samples stays that of the tone.
 float steady=1,worst=0;
 const auto delayed=[&](int samples){
  step=0;for(int i=0;i<400&&p.initialDelay!=samples;++i)run(1);
  run(20);worst=std::max(worst,step);return p.initialDelay==samples&&is(state,0)&&step<=steady*1.2f;
 };
 const auto press=[&](int cmd){const auto previous=historyAcks[cmd-undo].load();p.setParameter(&p,cmd,1.f);for(int i=0;i<400&&historyAcks[cmd-undo].load()==previous;++i)run(1);return historyAcks[cmd-undo].load()==previous+1;};
 const auto play=[&](bool on){transportPlays=on;transportKnown=!on;run(4);};
 const auto prepare=[&](int size){p.dispatcher(&p,effMainsChanged,0,0,nullptr,0);p.dispatcher(&p,effSetBlockSize,0,size,nullptr,0);p.dispatcher(&p,effMainsChanged,0,1,nullptr,0);};
 // Before playback: while it runs, the build with the overlay takes a write without a finger on the screen for automation, not for a step.
 const float gain=p.getParameter(&p,outputGain),lowered=gain*.9f;
 p.setParameter(&p,outputGain,lowered);run(100);
 play(true);
 p.setParameter(&p,abSlot,1.f);run(100);   // B starts as A
 p.setParameter(&p,phase,1.f);
 if(!is(state,.5f)||p.initialDelay!=0)return lost("no Pending during playback");
 if(!press(undo)||!is(phase,0)||!is(state,0)||p.getParameter(&p,outputGain)!=lowered)return lost("Undo of a waiting phase mode");
 if(!press(redo)||!is(phase,1)||!is(state,.5f)||p.initialDelay!=0)return lost("Redo of a waiting phase mode");
 step=0;run(50);steady=step;
 play(false);
 if(!delayed(delay)){std::fprintf(stderr,"delay %d, largest step %g, %g without a change\n",p.initialDelay,step,steady);return lost("Linear Phase after STOP");}
 play(true);p.setParameter(&p,abSlot,0.f);
 if(!is(phase,0)||!is(state,.5f)||p.initialDelay!=delay)return lost("A does not ask for its phase mode");
 play(false);
 if(!delayed(0))return lost("Zero Latency of A after STOP");
 p.setParameter(&p,abSlot,1.f);
 if(!is(phase,1)||!delayed(delay))return lost("Linear Phase of B");
 prepare(512);prepare(block);run(100);   // the tone starts again after the restart
 p.setParameter(&p,abSlot,0.f);
 if(!is(phase,0)||!delayed(0)){
  std::fprintf(stderr,"slot %g, phase %g, state %g, delay %d\n",p.getParameter(&p,abSlot),p.getParameter(&p,phase),p.getParameter(&p,state),p.initialDelay);
  return lost("the other A/B setting after a new buffer size");
 }
 for(int i=0;i<4;++i)if(!press(undo))return lost("Undo after a new buffer size");
 if(!is(phase,0)||!is(outputGain,lowered)||!press(undo)||!is(outputGain,gain)||p.initialDelay!=0||!is(state,0))return lost("the first steps after a new buffer size");
 transportKnown=false;
 std::printf("Phase modes in Undo and A/B, largest step at a change %g (%g without)\n",worst,steady);
 return true;
}

bool exercise(AEffect& p){
 for(int i=0;i<32;++i)processBlock(p); // resume schedules an initial reset
 // Command flags acknowledge rejected commands as well as successful
 // ones. Capture remains active for the whole gesture until Clear or Up.
 for(int command:{generate,generate,apply,clear}){
  if(command==clear){
   p.setParameter(&p,captureSource,1);p.setParameter(&p,captureReference,1);
   for(int i=0;i<6;++i)processBlock(p);
   if(p.getParameter(&p,captureSource)!=1||p.getParameter(&p,captureReference)!=1)return false;
  }
  auto& ack=acknowledgements[command-captureSource];
  const int before=ack.load();
  p.setParameter(&p,command,1);
  for(int i=0;i<200&&ack.load()==before;++i)processBlock(p);
  if(ack.load()!=before+1||p.getParameter(&p,command)!=0){
   std::fprintf(stderr,"Match command %d missing host acknowledgment\n",command);return false;
  }
 }
 for(int i=0;i<6;++i)processBlock(p);
 if(p.getParameter(&p,captureSource)!=0||p.getParameter(&p,captureReference)!=0)return false;
 // A Clear press and release between worker ticks must still cancel capture.
 p.setParameter(&p,captureSource,1);
 p.setParameter(&p,clear,1);p.setParameter(&p,clear,0);
 for(int i=0;i<200&&p.getParameter(&p,captureSource)!=0;++i)processBlock(p);
 if(p.getParameter(&p,captureSource)!=0)return false;
 return true;
}
}

// Every number with a unit prints it through the SDK, integers included; the detector cuts print Off at their end positions.
bool unitsReachHost(AEffect& p){
 const auto table=hostParams();
 for(std::size_t i=0;i<table.size();++i){
  const auto& h=table[i];
  if(h.unit.empty()||(h.kind!=HostParam::Kind::Int&&h.kind!=HostParam::Kind::Float))continue;
  char text[256]{};p.dispatcher(&p,effGetParamDisplay,int(i),0,text,0);
  if(!std::strstr(text,h.unit.c_str())&&!((h.id.find("_hpf")!=std::string::npos||h.id.find("_lpf")!=std::string::npos)&&std::strcmp(text,"Off")==0)){std::fprintf(stderr,"%s shows \"%s\" without %s\n",h.id.c_str(),text,h.unit.c_str());return false;}
 }
 return true;
}

// The Dynamic page through the module, as the MPC drives it: aliases of all 24 bands, then what the sound does.
class DynamicPage {
 using Field=synthyboy::plugin::BandParameter;
 static constexpr int slots=int(synthyboy::dsp::eq_parameters::capacity);
 AEffect& p;
 std::uint64_t sample=0;
 double hz=1000,amp=.25;
 // Level of the tone at the output in dB relative to the input, after `blocks` blocks of settling.
 double level(int blocks=160){
  double sum=0;constexpr int measured=64;
  for(int b=0;b<blocks+measured;++b){
   float c[4][block];float* io[]={c[0],c[1],c[2],c[3]};
   for(int i=0;i<block;++i,++sample)c[0][i]=c[1][i]=float(amp*std::sin(2*3.14159265358979323846*std::fmod(hz*double(sample)/44100,1.)));
   p.processReplacing(&p,io,io+2,block);std::this_thread::sleep_for(1ms);
   if(b>=blocks)for(const float x:c[2])sum+=double(x)*x;
  }
  return 10*std::log10(2*sum/(measured*block)/(amp*amp)+1e-30);
 }
 bool near(const char* what,double actual,double expected,double tolerance=.4){
  if(std::abs(actual-expected)<=tolerance)return true;
  std::fprintf(stderr,"%s: %g dB, expected %g\n",what,actual,expected);return false;
 }
 void set(int index,float value){p.setParameter(&p,index,value);}
 void setPhysical(int f,double value){   // threshold, range, attack, release, ratio, knee
  using namespace synthyboy::dsp;
  const double lo[]={dynamics_parameters::thresholdMin,dynamic_parameters::rangeMin,attackDialMin,releaseDialMin,dynamics_parameters::ratioMin,dynamics_parameters::kneeMin};
  const double hi[]={dynamics_parameters::thresholdMax,dynamic_parameters::rangeMax,envelope_parameters::attackMax,envelope_parameters::releaseMax,dynamics_parameters::ratioMax,dynamics_parameters::kneeMax};
  set(dynamicProxyBase+f,normOf(AdvKind::Float,float(lo[f]),float(hi[f]),0,f>=2&&f<=4?'g':'l',float(value)));
 }
 void select(int slot){set(selection,float(slot)/float(slots-1));for(int i=0;i<4;++i)processBlock(p);}
 bool aliases(){
  std::vector<std::array<int,3>> rows;   // alias, first numbered index, steps (0 = continuous)
  for(int f=0;f<int(dynamicFieldCount);++f)rows.push_back({dynamicProxyBase+f,-1-f,f==6?1:0});
  for(int f=0;f<int(extraFieldCount);++f)rows.push_back({extraProxyBase+f,100+f,1});
  for(const auto f:{ScHpf,ScLpf})rows.push_back({slotProxyIndex(f),200+int(f),0});
  const auto target=[](int code,std::size_t slot){return code<0?dynamicHostIndex(slot,std::size_t(-1-code)):code<200?extraHostIndex(slot,std::size_t(code-100)):slotHostIndex(slot,SlotIndex(code-200));};
  const auto value=[](int slot,std::size_t row,int steps){return steps?float((slot+int(row))%2):float(1+(slot*7+int(row)*5)%29)/31.f;};
  for(int s=0;s<slots;++s){select(s);for(std::size_t r=0;r<rows.size();++r)set(rows[r][0],value(s,r,rows[r][2]));}
  for(int i=0;i<100;++i)processBlock(p);
  for(int s=slots;s-->0;){
   select(s);
   for(std::size_t r=0;r<rows.size();++r){
    const float want=value(s,r,rows[r][2]),alias=p.getParameter(&p,rows[r][0]),numbered=p.getParameter(&p,target(rows[r][1],std::size_t(s)));
    if(std::abs(alias-want)>1e-5f||std::abs(numbered-want)>1e-5f){std::fprintf(stderr,"Band %d, alias %d: %g, numbered %g, expected %g\n",s+1,rows[r][0],double(alias),double(numbered),double(want));return false;}
   }
  }
  if(p.getParameter(&p,advIndex(AdvState))!=0){std::fprintf(stderr,"A dynamic setting was refused\n");return false;}
  for(int s=0;s<slots;++s)set(dynamicHostIndex(std::size_t(s),6),0.f);
  return true;
 }
 bool band(){
  constexpr int slot=9;
  constexpr int mode=extraProxyBase,autoTiming=extraProxyBase+2,autoThreshold=extraProxyBase+3,trigger=extraProxyBase+4,detector=extraProxyBase+1;
  synthyboy::dsp::BandConfig bell;bell.frequency=1000;bell.q=2;
  select(slot);
  set(bandHostIndex(slot,int(Field::Frequency)),float(*BandBinding::read(bell,Field::Frequency)));
  set(bandHostIndex(slot,int(Field::Q)),float(*BandBinding::read(bell,Field::Q)));
  set(bandHostIndex(slot,int(Field::Enabled)),1.f);
  for(const int f:{mode,detector,autoTiming,autoThreshold,trigger})set(f,0.f);
  set(slotProxyIndex(ScHpf),0.f);set(slotProxyIndex(ScLpf),1.f);
  setPhysical(0,-24);setPhysical(1,-20);setPhysical(2,5);setPhysical(3,1000);setPhysical(4,4);setPhysical(5,0);
  set(dynamicProxyBase+6,1.f);
  // 12 dB above the threshold at 4:1 is 9 dB less; Range stops it earlier or turns it into a boost.
  bool ok=near("Compress",level(),-9);
  setPhysical(1,-6);ok=near("Range -6",level(),-6)&&ok;
  setPhysical(1,20);ok=near("Range +20",level(),9)&&ok;
  setPhysical(1,-20);set(mode,1.f);ok=near("Expand above the threshold",level(),0)&&ok;
  setPhysical(3,150);setPhysical(0,-6);ok=near("Expand below the threshold",level(),-18,.8)&&ok;   // the gain falls with Release
  set(mode,0.f);setPhysical(0,-24);
  set(detector,1.f);setPhysical(2,200);setPhysical(3,200);ok=near("RMS",level(700),-6.75)&&ok;   // the sine's RMS is 3 dB below its peak
  set(detector,0.f);setPhysical(2,5);setPhysical(3,1000);set(autoTiming,1.f);ok=near("Auto Timing",level(),-9)&&ok;set(autoTiming,0.f);
  // Auto Threshold follows the steady level and stays 6 dB above it, so a steady tone is left alone and a step is not.
  set(autoThreshold,1.f);ok=near("Auto Threshold, steady",level(1800),0,.1)&&ok;
  amp=1;ok=near("Auto Threshold, step",level(40),-3.7,.7)&&ok;amp=.25;   // three quarters of 12 dB less the 6 dB margin and what the threshold has followed in 0.2 s (1 dB)
  set(autoThreshold,0.f);
  // A 6 kHz tone: the Linked detector does not hear it, the Free one does; Listen plays what the detector hears.
  hz=6000;
  ok=near("Linked, tone outside the band",level(300),0,.1)&&ok;
  set(listen,1.f);const double linked=level();
  set(trigger,1.f);const double free=level();
  ok=linked<-15&&near("Listen, Free",free,0,.1)&&ok;
  if(linked>=-15)std::fprintf(stderr,"Listen, Linked: %g dB\n",linked);
  set(slotProxyIndex(ScLpf),slotNorm(ScLpf,1500));ok=near("Listen, SC LPF",level(),-24.1,.3)&&ok;
  hz=200;set(slotProxyIndex(ScHpf),slotNorm(ScHpf,2000));ok=near("Listen, SC HPF above the LPF",level(),-40,1)&&ok;
  // The other band has no dynamics: Listen ends and the plain sound is back.
  select(3);for(int i=0;i<60;++i)processBlock(p);
  if(p.getParameter(&p,listen)!=0){std::fprintf(stderr,"Listen stayed on for a band without dynamics\n");ok=false;}
  ok=near("Output after Listen",level(),0,.1)&&ok;
  select(slot);set(dynamicProxyBase+6,0.f);hz=1000;
  return near("Dynamic bypass",level(),0,.1)&&ok;
 }
 bool spectral(){
  constexpr int on=advIndex(SpectralEnabled),fft=advIndex(SpectralFft),state=advIndex(AdvState);
  const int dry=p.initialDelay;bool ok=true;
  const auto live=[&](AdvIndex i,float v){set(advIndex(i),advNorm(i,v));};
  const auto stoppedAt=[&](int delay){transportPlays=false;transportKnown=true;for(int i=0;i<600&&p.initialDelay!=delay;++i)processBlock(p);
   if(p.initialDelay==delay&&reaches(p,state,0))return true;std::fprintf(stderr,"Delay after STOP %d, expected %d\n",p.initialDelay,delay);return false;};
  const auto play=[&]{transportKnown=false;transportPlays=true;for(int i=0;i<4;++i)processBlock(p);};   // the module sees the transport with the next block
  set(advIndex(SpectralAutoThreshold),0.f);live(SpectralThreshold,-36);live(SpectralRange,-24);live(SpectralAttack,0);live(SpectralRelease,50);
  hz=44100./1024*24;   // the centre of a bin at 1024 and at 4096
  play();set(on,1.f);set(fft,advNorm(SpectralFft,1));
  ok=reaches(p,state,.5f)&&p.initialDelay==dry&&near("Spectral during playback",level(),0,.1)&&ok;
  ok=stoppedAt(dry+1024)&&ok;
  // Half of the 24 dB above the threshold in the tone's bin, less in the bins beside it.
  const double small=level();play();set(fft,advNorm(SpectralFft,3));
  ok=reaches(p,state,.5f)&&p.initialDelay==dry+1024&&ok;
  ok=stoppedAt(dry+4096)&&ok;
  const double large=level(400);
  if(small>-9||small<-12.1||std::abs(small-large)>.5){std::fprintf(stderr,"Spectral: %g dB at 1024, %g dB at 4096\n",small,large);ok=false;}
  play();
  live(SpectralRange,-6);ok=near("Spectral Range",level(400),-6,.3)&&ok;
  live(SpectralRange,12);const double boost=level(400);if(boost<8||boost>12.1){std::fprintf(stderr,"Spectral boost %g dB\n",boost);ok=false;}
  // Two octaves above 1 kHz a Tilt of 12 dB/oct puts the threshold above the tone; the opposite Tilt lets Range stop the gain.
  hz*=4;live(SpectralRange,-14);live(SpectralTilt,12);ok=near("Spectral Tilt +12",level(400),-.25,.2)&&ok;   // the middle of the 6 dB knee
  live(SpectralTilt,-12);ok=near("Spectral Tilt -12",level(400),-14,.3)&&ok;
  live(SpectralTilt,0);live(SpectralRange,-24);set(advIndex(SpectralAutoThreshold),1.f);const double steady=level(1800);   // a steady tone stands out of its surroundings for as long as it lasts
  if(steady>-15||steady<-24.1){std::fprintf(stderr,"Adaptive, steady %g dB\n",steady);ok=false;}
  // Delta plays what the stage takes out; outside the range it takes nothing out.
  set(advIndex(SpectralAutoThreshold),0.f);live(SpectralRange,-6);set(advIndex(SpectralDelta),1.f);ok=near("Delta",level(400),-6.04,.3)&&ok;
  live(SpectralHigh,float(hz/4));if(const double rest=level(400);rest>-60){std::fprintf(stderr,"Delta outside the range %g dB\n",rest);ok=false;}
  set(advIndex(SpectralDelta),0.f);ok=near("Outside the range",level(400),0,.1)&&ok;live(SpectralHigh,20000);
  ok=near("Inside the range",level(400),-6,.3)&&ok;
  set(on,0.f);ok=reaches(p,state,.5f)&&ok;ok=near("Off during playback",level(),0,.1)&&p.initialDelay==dry+4096&&ok;ok=stoppedAt(dry)&&near("Spectral off",level(),0,.1)&&ok;
  transportKnown=transportPlays=false;
  return ok;
 }
public:
 explicit DynamicPage(AEffect& e):p(e){}
 bool run(){for(int i=0;i<32;++i)processBlock(p);return aliases()&&band()&&spectral()&&std::printf("Dynamic page: 24 bands, detector, Listen and spectral settings passed\n")>0;}
};

// Every parameter through the module, one at a time: it keeps what was written, only its own alias moves with it, the
// alias of each band shows the same value and text, and a saved project and the other A/B setting bring all of them back.
class EveryParameter {
 static constexpr int slots=int(synthyboy::dsp::eq_parameters::capacity),fields=int(synthyboy::plugin::bandFieldCount);
 using Values=std::vector<float>;
 AEffect& p;
 const std::vector<HostParam> table=hostParams();
 std::vector<std::pair<int,std::array<int,slots>>> aliases;   // alias, numbered parameter of every band
 int slot=0,faults=0;
 void run(int blocks){for(int i=0;i<blocks;++i)processBlock(p);}
 Values all()const{Values v;for(int i=0;i<int(table.size());++i)v.push_back(p.getParameter(&p,i));return v;}
 std::string text(int i)const{char t[256]{};p.dispatcher(&p,effGetParamDisplay,i,0,t,0);return t;}
 bool starts(int i,const char* s)const{return table[std::size_t(i)].id.rfind(s,0)==0;}
 bool alias(int i)const{for(const auto& a:aliases)if(a.first==i)return true;return false;}
 // Written by the module itself: delay, state and Auto Gain readouts, the overlay number.
 bool readout(int i)const{return starts(i,"adv_")||starts(i,"overlay_instance")||starts(i,"out_autoGainDb");}
 // Buttons that act and go back, or that change other parameters on purpose. The other cases press them.
 bool button(int i)const{
  for(const char* s:{"act_","match_capture","match_generate","match_apply","match_clear","view_list","view_sketch","selected_solo","spectral_delta","out_delta","sidechain_listen","out_autoGainCapture","ab_slot","stereo_mono","selected_band"})if(starts(i,s))return true;
  return false;
 }
 bool setting(int i)const{return !readout(i)&&!button(i)&&!alias(i)&&i<qLinkBase;}   // knobsFollowTheView turns the Q-Links
 int steps(int i)const{
  const auto& h=table[std::size_t(i)];const auto ends=[&](const char* s){const std::string e=s;return h.id.size()>=e.size()&&h.id.compare(h.id.size()-e.size(),e.size(),e)==0;};
  if(h.kind==HostParam::Kind::Choice)return int(h.choices.size());
  if(h.kind==HostParam::Kind::Int)return int(h.max-h.min)+1;
  if(ends("filterType"))return 10;
  if(ends("placement"))return 5;
  return h.kind==HostParam::Kind::Bool||ends("_enabled")||ends("_swap")||ends("_bypass")||ends("_polarity")?2:0;
 }
 // Two sets of values. In both, neighbours and the bands differ, so a value that lands beside its place is seen.
 float value(int i,int set)const{const int n=steps(i);return n?float((i+i/n+set)%n)/float(n-1):float(3+(i*7+set*23)%59)/64.f;}
 void fault(const char* what,int i,double got,double want){
  if(++faults<=20)std::fprintf(stderr,"%s: %d %s is %g, expected %g\n",what,i,table[std::size_t(i)].id.c_str(),got,want);
 }
 void compare(const char* what,const Values& want,const std::function<bool(int)>& counts){
  const auto now=all();
  for(int i=0;i<int(now.size());++i)if(counts(i)&&std::abs(now[std::size_t(i)]-want[std::size_t(i)])>1e-5f)fault(what,i,now[std::size_t(i)],want[std::size_t(i)]);
 }
 void follow(Values& v)const{
  v[std::size_t(selection)]=float(slot)/float(slots-1);
  for(const auto& [a,own]:aliases)v[std::size_t(a)]=v[std::size_t(own[std::size_t(slot)])];
  for(int k=0;k<qLinkCount;++k){const int target=QLinks::target(k,[&](int i){return v[std::size_t(i)];});v[std::size_t(qLinkBase+k)]=target<0?0.f:v[std::size_t(target)];}
 }
 void select(int s){slot=s;p.setParameter(&p,selection,float(s)/float(slots-1));run(4);}
public:
 explicit EveryParameter(AEffect& e):p(e){
  const auto add=[&](int a,auto&& own){std::array<int,slots> n{};for(int s=0;s<slots;++s)n[std::size_t(s)]=own(std::size_t(s));aliases.push_back({a,n});};
  for(int f=0;f<fields;++f)add(selection+1+f,[&](std::size_t s){return bandHostIndex(s,std::size_t(f));});
  for(int f=0;f<int(dynamicFieldCount);++f)add(dynamicProxyBase+f,[&](std::size_t s){return dynamicHostIndex(s,std::size_t(f));});
  for(int f=0;f<int(extraFieldCount);++f)add(extraProxyBase+f,[&](std::size_t s){return extraHostIndex(s,std::size_t(f));});
  for(int f=0;f<SlotCount;++f)add(slotProxyIndex(SlotIndex(f)),[&](std::size_t s){return slotHostIndex(s,SlotIndex(f));});
 }
 bool test(){
  const auto stable=[&](int i){return !readout(i)&&!button(i);};
  run(32);select(5);
  auto want=all();int written=0;
  // 1. One parameter at a time.
  for(int i=0;i<int(table.size());++i)if(setting(i)){
   const float v=value(i,0);
   p.setParameter(&p,i,v);want[std::size_t(i)]=v;follow(want);run(3);++written;
   const int before=faults;compare("After a write",want,stable);
   if(faults!=before){std::fprintf(stderr," ^ after writing %d %s\n",i,table[std::size_t(i)].id.c_str());want=all();}
  }
  run(150);compare("After all writes",want,stable);
  // 2. The aliases show each band, with the same text.
  for(int s=0;s<slots;++s){
   select(s);follow(want);compare("Band selected",want,[&](int i){return stable(i)&&!starts(i,"chip_page");});
   for(const auto& [a,own]:aliases)if(text(a)!=text(own[std::size_t(s)])){++faults;std::fprintf(stderr,"Band %d: %s reads \"%s\", %s reads \"%s\"\n",s+1,table[std::size_t(a)].id.c_str(),text(a).c_str(),table[std::size_t(own[std::size_t(s)])].id.c_str(),text(own[std::size_t(s)]).c_str());}
  }
  want=all();
  // 3. A write through an alias reaches the selected band only. The value a type does not use stays (see unusedValuesStay).
  for(const int s:{0,11,23}){
   select(s);follow(want);want[selection]=p.getParameter(&p,selection);
   for(const auto& [a,own]:aliases){
    const int target=own[std::size_t(s)];const float v=value(target,1);
    const bool flat=std::lround(want[std::size_t(bandHostIndex(std::size_t(s),4))]*9)==9;
    const bool hidden=(a==selection+1+2&&flat)||(a==slotProxyIndex(FlatTiltSlope)&&!flat);
    p.setParameter(&p,a,v);if(!hidden)want[std::size_t(target)]=v;follow(want);run(3);
    const int before=faults;compare("After an alias write",want,[&](int i){return stable(i)&&!starts(i,"chip_page");});
    if(faults!=before){std::fprintf(stderr," ^ after writing alias %d %s of band %d\n",a,table[std::size_t(a)].id.c_str(),s+1);want=all();}
   }
  }
  run(150);want=all();
  // 4. A saved project.
  void* data=nullptr;const auto size=p.dispatcher(&p,effGetChunk,0,0,&data,0);
  if(size<=0||!data)return false;
  const std::vector<char> saved(static_cast<char*>(data),static_cast<char*>(data)+size);
  const auto other=[&]{for(int i=0;i<int(table.size());++i)if(setting(i))p.setParameter(&p,i,value(i,2));run(150);};
  other();
  if(!p.dispatcher(&p,effSetChunk,0,size,const_cast<char*>(saved.data()),0))return false;
  run(150);compare("Project loaded",want,stable);
  // 5. The other A/B setting: the bands, dynamics and the stages behind them come back, the display settings stay. A cut keeps the slope
  // the filter has, and a value that the type of its band does not use may differ.
  const auto heard=[&](int i){
   if(!setting(i)||starts(i,"analyzer_")||starts(i,"match_")||starts(i,"view_")||starts(i,"chip_")||starts(i,"stereo_link")||starts(i,"phase_")||starts(i,"spectral_enabled")||starts(i,"spectral_fft")||
      starts(i,"out_character")||starts(i,"out_oversampling")||starts(i,"out_autoGain")||starts(i,"stereo_monitor"))return false;   // the monitor is a way to listen: both sides share it
   return table[std::size_t(i)].id.find("cutSlopeFine")==std::string::npos&&table[std::size_t(i)].id.find("cutMode")==std::string::npos;
  };
  constexpr int ab=actionHostBase+ActAbSlot;
  const float here=p.getParameter(&p,ab);
  p.setParameter(&p,ab,1.f-here);run(150);
  other();
  p.setParameter(&p,ab,here);run(200);
  if(p.getParameter(&p,ab)!=here)fault("A/B",ab,p.getParameter(&p,ab),here);
  compare("A/B back",want,heard);
  if(p.getParameter(&p,advIndex(AdvState))==1.f)fault("Settings State",advIndex(AdvState),1,0);
  std::printf("%d parameters written, read back, saved and recalled; %d aliases on %d bands; %d faults\n",written,int(aliases.size()),slots,faults);
  return faults==0;
 }
};

// The dials of the pages show what the host was told last. True when it was told every value of `now` that differs from `before`.
bool toldHost(AEffect& p,const std::vector<float>& before,const std::vector<float>& now,int first){
 for(std::size_t i=0;i<now.size();++i)if(now[i]!=before[i]&&reported[std::size_t(first)+i]!=now[i]){
  std::fprintf(stderr,"Parameter %zu is %g, the host was told %g\n",std::size_t(first)+i,p.getParameter(&p,first+int(i)),reported[std::size_t(first)+i].load());return false;
 }
 return true;
}

// The MPC's preset selector: names, whole programs as one Undo step, and a project whose program is selected again after its state.
bool programsLoad(AEffect& p){
 const auto lost=[](const char* what){std::fprintf(stderr,"Programs: %s\n",what);transportPlays=transportKnown=false;return false;};
 const auto run=[&](int blocks){for(int i=0;i<blocks;++i)processBlock(p,.1f);};
 const auto snapshot=[&]{std::vector<float> v;for(int i=1;i<viewHostBase;++i)v.push_back(p.getParameter(&p,i));return v;};
 const auto select=[&](int n){p.dispatcher(&p,effGetProgram,0,0,nullptr,0);p.dispatcher(&p,effSetProgram,0,n,nullptr,0);run(60);};
 const auto bandType=[&](std::size_t s){return p.getParameter(&p,bandHostIndex(s,int(synthyboy::plugin::BandParameter::Type)));};
 const auto current=[&]{char name[32]{};p.dispatcher(&p,effGetProgramName,0,0,name,0);return std::string(name);};
 if(p.numPrograms!=int(programCount())||p.dispatcher(&p,effGetProgram,0,0,nullptr,0)!=0||current()!="Init")return lost("wrong list");
 for(int i=0;i<p.numPrograms;++i){char name[32]{};if(!p.dispatcher(&p,effGetProgramNameIndexed,i,0,name,0)||programByName(name)!=i)return lost("wrong name");}
 run(60);
 const auto factory=snapshot();
 const int vocal=programByName("Vocal De-Ess"),kick=programByName("Kick Punch");
 transportPlays=true;run(4);   // a program is an edit also during playback
 constexpr int bypass=[]{for(std::size_t f=0;f<pageHostCount;++f)if(pageHostFields[f].key=="bypass")return int(pageHostBase+f);return -1;}();
 p.setParameter(&p,bypass,1.f);run(60);
 const auto shown=snapshot();for(auto& v:reported)v=-1.f;
 select(vocal);
 if(!toldHost(p,shown,snapshot(),1))return lost("the dials keep the values from before the program");
 if(current()!="Vocal De-Ess"||p.getParameter(&p,bypass)!=1.f||p.getParameter(&p,dynamicHostIndex(1,dynamicFieldCount-1))!=1.f)return lost("the program did not arrive");
 const auto deEss=snapshot();
 // Quality settings are the user's, also when the program switches the stage off that uses them.
 p.setParameter(&p,advIndex(PhaseMode),1.f);p.setParameter(&p,advIndex(PhaseQuality),0.f);p.setParameter(&p,advIndex(OutOversampling),0.f);run(60);
 select(kick);
 if(p.getParameter(&p,advIndex(PhaseMode))!=0.f||p.getParameter(&p,advIndex(PhaseQuality))!=0.f||p.getParameter(&p,advIndex(OutOversampling))!=0.f)return lost("the program changed the quality settings or kept the phase mode");
 if(snapshot()==deEss||p.getParameter(&p,dynamicHostIndex(1,dynamicFieldCount-1))!=0.f)return lost("the next program kept the old bands");
 const auto undoes=historyAcks[0].load();
 p.setParameter(&p,undo,1.f);for(int i=0;i<200&&historyAcks[0].load()==undoes;++i)run(1);run(20);
 for(std::size_t s=0;s<24;++s)if(bandType(s)!=deEss[std::size_t(bandHostIndex(s,int(synthyboy::plugin::BandParameter::Type))-1)])return lost("one Undo did not bring the program before back");
 // An edited program in a project: the host may select it once more after the state.
 select(kick);
 const int gain=bandHostIndex(1,int(synthyboy::plugin::BandParameter::Gain));
 p.setParameter(&p,gain,.8f);run(60);
 void* data=nullptr;const auto size=p.dispatcher(&p,effGetChunk,0,0,&data,0);
 const std::vector<char> saved(static_cast<char*>(data),static_cast<char*>(data)+size);
 select(0);
 auto init=snapshot();init[std::size_t(bypass-1)]=factory[std::size_t(bypass-1)];
 for(int i=1;i<pageHostBase;++i)if(init[std::size_t(i-1)]!=factory[std::size_t(i-1)])return lost("Init is not the factory state");
 if(!p.dispatcher(&p,effSetChunk,0,size,const_cast<char*>(saved.data()),0)||current()!="Kick Punch")return lost("the project lost its program");
 select(kick);
 if(p.getParameter(&p,gain)!=.8f)return lost("the program of the project threw the edits away");
 select(kick);
 if(p.getParameter(&p,gain)==.8f)return lost("the program could not be selected again");
 // Every program arrives as it is written, without delay, and its sound passes.
 p.setParameter(&p,bypass,0.f);
 for(int n=0;n<p.numPrograms;++n){
  select(n);
  const auto& program=factoryPrograms()[std::size_t(n)];const std::string name=program.name;
  if(p.getParameter(&p,advIndex(AdvState))!=0||p.initialDelay!=0)return lost((name+" was refused or adds delay").c_str());
  for(std::size_t s=0;s<program.count;++s){
   const auto& want=program.bands[s];
   BandBinding::NormalizedBand host{};for(std::size_t f=0;f<host.size();++f)host[f]=p.getParameter(&p,bandHostIndex(s,f));
   const auto got=BandBinding::decode({},host);
   const double slope=want.slope?slotPlain(CutSlopeFine,p.getParameter(&p,slotHostIndex(s,CutSlopeFine)))*3+3:0;
   if(!got||!got->enabled||got->type!=want.type||got->placement!=want.placement||std::abs(got->frequency/want.frequency-1)>1e-4||std::abs(got->gain-want.gain)>1e-3||std::abs(got->q/want.q-1)>1e-4||
      slope!=want.slope||(p.getParameter(&p,dynamicHostIndex(s,dynamicFieldCount-1))>=.5f)!=(want.rangeDb!=0))return lost((name+": band "+std::to_string(s+1)+" is not as written").c_str());
  }
  // The gain of the whole program for a quiet mono sound, from 20 Hz to 18 kHz.
  constexpr int length=8192;std::vector<float> h[2];
  for(int b=-300;b<length/block;++b){   // silence first: the tone of the waits has died away
   float c[4][block]{};float* io[]={c[0],c[1],c[2],c[3]};if(b==0)c[0][0]=c[1][0]=.01f;
   p.processReplacing(&p,io,io+2,block);std::this_thread::sleep_for(300us);
   if(b>=0)for(int i=0;i<2;++i)h[i].insert(h[i].end(),c[2+i],c[2+i]+block);
  }
  std::printf("%-22s",name.c_str());
  for(const double hz:{20.,50.,100.,200.,300.,1000.,3000.,6500.,11000.,18000.}){
   double re=0,im=0;for(int i=0;i<length;++i){const double a=2*3.14159265358979323846*hz*i/44100;re+=(h[0][i]+h[1][i])*std::cos(a);im-=(h[0][i]+h[1][i])*std::sin(a);}
   const double db=20*std::log10(std::hypot(re,im)/.02+1e-12);std::printf(" %7.1f",db);
   if(!std::isfinite(db)||db>8)return lost((name+" is far too loud").c_str());
  }
  std::printf("\n");
 }
 transportPlays=false;
 std::printf("%d factory programs: names, values, no delay, one Undo step, project reload\n",p.numPrograms);
 return true;
}

// A project and a user preset through the module: into a new instance and into a running one, stopped and during playback, at other
// sample rates, between two audio blocks, and with settings that no filter can realise. A new instance that got the same state before
// its first prepare is the reference for the parameters and for the sound.
class Recall {
 using Field=synthyboy::plugin::BandParameter;
 using Chunk=std::vector<char>;
 using Make=AEffect*(*)(audioMasterCallback);
 static constexpr int state=advIndex(AdvState),slotAB=actionHostBase+ActAbSlot,slots=int(synthyboy::dsp::eq_parameters::capacity);
 AEffect& p;const Make make;
 const std::vector<HostParam> table=hostParams();
 std::vector<AEffect*> made;
 int faults=0;
 static int band(int s,Field f){return bandHostIndex(std::size_t(s),std::size_t(f));}
 static int page(const char* key){for(std::size_t i=0;i<pageHostCount;++i)if(pageHostFields[i].key==key)return int(pageHostBase+i);std::abort();}
 static void adv(AEffect& e,AdvIndex i,float plain){e.setParameter(&e,advIndex(i),advNorm(i,plain));}
 static void run(AEffect& e,int blocks){for(int i=0;i<blocks;++i)processBlock(e,.1f);}
 static void play(AEffect& e,bool on){transportPlays=on;transportKnown=!on;run(e,4);}
 static void prepare(AEffect& e,double rate){e.dispatcher(&e,effMainsChanged,0,0,nullptr,0);e.dispatcher(&e,effSetSampleRate,0,0,nullptr,float(rate));e.dispatcher(&e,effSetBlockSize,0,block,nullptr,0);e.dispatcher(&e,effMainsChanged,0,1,nullptr,0);}
 static Chunk save(AEffect& e){void* d=nullptr;const auto n=e.dispatcher(&e,effGetChunk,0,0,&d,0);return n>0&&d?Chunk(static_cast<char*>(d),static_cast<char*>(d)+n):Chunk{};}
 // The state as version 0.5.0 wrote it: the host table ended at index 802, and the SDK stores a record (id, two values) for each parameter.
 static Chunk from050(const Chunk& c){
  constexpr std::uint32_t known=803;std::uint32_t count=0;std::memcpy(&count,c.data()+8,4);if(count<=known)return {};
  std::size_t at=12,cut=0;for(std::uint32_t i=0;i<count;++i){if(i==known)cut=at;at+=1+std::uint8_t(c[at])+8;}
  Chunk out(c.begin(),c.begin()+std::ptrdiff_t(cut));out.insert(out.end(),c.begin()+std::ptrdiff_t(at),c.end());std::memcpy(out.data()+8,&known,4);return out;
 }
 static bool load(AEffect& e,const Chunk& c){return e.dispatcher(&e,effSetChunk,0,VstIntPtr(c.size()),const_cast<char*>(c.data()),0)!=0;}
 AEffect& fresh(const Chunk& c,double rate=44100){
  auto* e=make(host);made.push_back(e);
  e->dispatcher(e,effOpen,0,0,nullptr,0);e->dispatcher(e,effSetProgram,0,0,nullptr,0);load(*e,c);prepare(*e,rate);run(*e,40);return *e;
 }
 void fault(const std::string& what){if(++faults<=30)std::fprintf(stderr,"Recall: %s\n",what.c_str());}
 // Readouts, the overlay number, the Q-Links and the buttons that go back by themselves are not part of the state.
 bool stored(int i)const{
  if(i<1||i>=qLinkBase)return false;
  for(const char* s:{"adv_","overlay_instance","out_autoGainDb","act_","match_","view_list","view_sketch","selected_solo","spectral_delta","out_delta","sidechain_listen","out_autoGainCapture"})if(table[std::size_t(i)].id.rfind(s,0)==0)return false;
  return true;
 }
 std::string difference(AEffect& a,AEffect& b)const{
  std::string list;int count=0;
  for(int i=0;i<int(table.size());++i)if(stored(i)&&std::abs(a.getParameter(&a,i)-b.getParameter(&b,i))>1e-5f&&++count<=4)list+=" "+table[std::size_t(i)].id;
  return count?std::to_string(count)+" parameters differ:"+list:list;
 }
 // Independent noise on both sides through both instances: the largest difference between the outputs once they have settled.
 static double apart(AEffect& a,AEffect& b){
  std::uint32_t seed=1;double worst=0,level=0;const int settle=(a.initialDelay+b.initialDelay)/block+350;
  for(int n=0;n<settle+80;++n){
   float in[2][block],x[2][block],y[2][block];
   for(auto& side:in)for(float& v:side){seed=seed*1664525u+1013904223u;v=.1f*(float(seed>>8)/8388608.f-1.f);}
   float* i[]={in[0],in[1]};float* o[]={x[0],x[1]};float* q[]={y[0],y[1]};
   a.processReplacing(&a,i,o,block);b.processReplacing(&b,i,q,block);std::this_thread::sleep_for(1ms);
   if(n>=settle)for(int s=0;s<2;++s)for(int k=0;k<block;++k){worst=std::max(worst,double(std::abs(x[s][k]-y[s][k])));level=std::max(level,double(std::abs(y[s][k])));}
  }
  return level>1e-3?worst:1.;   // two silent instances are no match
 }
 void same(const char* what,AEffect& e,AEffect& reference,float shown=0){
  run(e,180);   // a limiter with another delay is rebuilt after 300 ms of rest
  if(!reaches(e,state,shown))fault(std::string(what)+": Settings State");
  if(const auto d=difference(e,reference);!d.empty())fault(std::string(what)+": "+d);
  if(e.initialDelay!=reference.initialDelay)fault(std::string(what)+": delay "+std::to_string(e.initialDelay)+" instead of "+std::to_string(reference.initialDelay));
  else if(const double d=apart(e,reference);d>1e-4)fault(std::string(what)+": the sound differs by "+std::to_string(d));
 }
public:
 Recall(AEffect& e,Make m):p(e),make(m){}
 ~Recall(){for(auto* e:made){e->dispatcher(e,effMainsChanged,0,0,nullptr,0);e->dispatcher(e,effClose,0,0,nullptr,0);}transportPlays=transportKnown=false;}
 bool test(){
  play(p,false);
  // The state of the B side: bands on Left and Mid, one of them dynamic, Linear Phase, limiter, mono.
  auto& source=fresh(save(p));
  const Chunk plain=save(source);
  source.setParameter(&source,slotAB,1.f);run(source,60);
  const auto bell=[](AEffect& e,int s,double hz,double gain,float placement){
   synthyboy::dsp::BandConfig b;b.frequency=hz;b.gain=gain;
   for(const auto f:{Field::Type,Field::Frequency,Field::Gain,Field::Q})e.setParameter(&e,band(s,f),float(*BandBinding::read(b,f)));
   e.setParameter(&e,band(s,Field::Placement),placement);e.setParameter(&e,band(s,Field::Enabled),1.f);
  };
  bell(source,0,1000,6,.25f);bell(source,7,3000,-4,.75f);bell(source,23,200,3,0);
  source.setParameter(&source,dynamicHostIndex(7,dynamicFieldCount-1),1.f);
  source.setParameter(&source,selection,7.f/23);source.setParameter(&source,page("outputGainDb"),.45f);
  source.setParameter(&source,limiterHostBase,1.f);adv(source,PhaseMode,2);adv(source,PhaseQuality,1);
  run(source,60);if(!reaches(source,state,0))return false;
  const Chunk full=save(source);
  // The other state: A side, no delay, other bands.
  auto& second=fresh(plain);
  bell(second,0,500,-6,0);bell(second,3,5000,5,.5f);second.setParameter(&second,page("sideGainDb"),.7f);run(second,60);
  const Chunk light=save(second);
  auto& wantFull=fresh(full);auto& wantLight=fresh(light);
  if(wantFull.initialDelay<2047||wantLight.initialDelay!=0)fault("a new instance has the wrong delay");
  same("project into a new instance",wantFull,source);same("second project into a new instance",wantLight,second);
  {const Chunk older=from050(full);if(older.empty())fault("no parameters after 0.5.0");else same("project of 0.5.0 into a new instance",fresh(older),source);}
  // Into the running instance.
  const auto values=[&]{std::vector<float> v;for(int i=1;i<viewHostBase;++i)v.push_back(p.getParameter(&p,i));return v;};
  const auto shown=values();for(auto& v:reported)v=-1.f;
  load(p,full);auto loaded=values();run(p,40);
  for(std::size_t i=0;i<loaded.size();++i)if(!stored(int(i)+1))loaded[i]=shown[i];   // readouts go on by themselves
  if(!toldHost(p,shown,loaded,1))fault("the dials keep the values from before the preset");
  same("preset while stopped",p,wantFull);
  load(p,light);same("preset without delay while stopped",p,wantLight);
  // No audio block between the load and the reading: nothing acts on the stored values.
  load(p,full);std::this_thread::sleep_for(60ms);
  if(const auto d=difference(p,wantFull);!d.empty())fault("before the first block: "+d);
  same("first block later",p,wantFull);
  // Loads at every moment of the control thread, during playback. The half that changes no delay sounds at once.
  play(p,true);
  int torn=0;std::string first;
  for(int i=0;i<120;++i){
   const bool heavy=i%2==0;load(p,heavy?full:light);
   std::this_thread::sleep_for(std::chrono::microseconds(i*370%7000));run(p,14);
   if(const auto d=difference(p,heavy?wantFull:wantLight);!d.empty()&&++torn==1)first=d;
  }
  if(torn)fault(std::to_string(torn)+" of 120 loads during playback lost values, first: "+first);
  play(p,false);same("after 120 loads and STOP",p,wantLight);
  // A preset during playback is one Undo step, its delay waits for STOP, and an edit made meanwhile stays.
  play(p,true);load(p,full);
  if(!reaches(p,state,.5f)||p.initialDelay!=0)fault("a delay was not left waiting during playback");
  run(p,150);const auto acks=historyAcks[0].load();p.setParameter(&p,undo,1.f);for(int i=0;i<400&&historyAcks[0].load()==acks;++i)run(p,1);
  run(p,40);
  for(int s=0;s<slots;++s)for(const auto f:{Field::Enabled,Field::Gain,Field::Frequency})if(std::abs(p.getParameter(&p,band(s,f))-wantLight.getParameter(&wantLight,band(s,f)))>1e-5f){fault("one Undo did not take the preset back");s=slots;break;}
  load(p,full);run(p,60);
  const int gain=band(23,Field::Gain);const float edited=.7f;
  p.setParameter(&p,gain,edited);run(p,60);play(p,false);
  wantFull.setParameter(&wantFull,gain,edited);run(wantFull,60);
  same("edit while the delay waited",p,wantFull);
  wantFull.setParameter(&wantFull,gain,source.getParameter(&source,gain));run(wantFull,60);
  // The side that was in use keeps its settings when the preset belongs to the other side.
  load(p,light);same("back on side A",p,wantLight);
  load(p,full);same("side B again",p,wantFull);
  p.setParameter(&p,slotAB,0.f);run(p,60);
  {const int f=band(3,Field::Enabled);if(p.getParameter(&p,f)!=wantLight.getParameter(&wantLight,f)||p.getParameter(&p,band(0,Field::Gain))!=wantLight.getParameter(&wantLight,band(0,Field::Gain)))fault("side A lost its settings to the preset of side B");}
  // Another sample rate and back.
  load(p,full);run(p,60);
  for(const double rate:{48000.,96000.,44100.}){prepare(p,rate);run(p,60);auto& w=fresh(full,rate);same(("sample rate "+std::to_string(int(rate))).c_str(),p,w);}
  // A damaged file changes nothing.
  if(load(p,Chunk(full.begin(),full.end()-40))||load(p,Chunk(30,'x')))fault("a damaged state was accepted");
  same("after damaged states",p,wantFull);
  // Shelves stacked on one frequency exceed what the convolver of Linear Phase can hold.
  auto& heavy=fresh(plain);
  for(int s=0;s<slots;++s)for(const auto& [f,v]:{std::pair{Field::Type,1.f/9},{Field::Frequency,.9f},{Field::Q,1.f},{Field::Gain,1.f},{Field::Enabled,1.f}})heavy.setParameter(&heavy,band(s,f),v);
  run(heavy,100);

  adv(heavy,PhaseMode,2);
  const Chunk impossible=save(heavy);
  auto& project=fresh(impossible);
  if(!reaches(project,state,1.f)||project.initialDelay!=0)fault("an impossible project does not show Rejected without delay");
  // It plays without the phase mode, and can be repaired. (All 24 shelves together overflow, so the sound is compared with one.)
  adv(heavy,PhaseMode,0);
  for(auto* e:{&heavy,&project})for(int s=1;s<slots;++s)e->setParameter(e,band(s,Field::Enabled),0.f);
  {run(heavy,60);run(project,60);const double d=apart(project,heavy);if(d>1e-4)fault("an impossible project sounds wrong by "+std::to_string(d));}
  load(project,full);same("a good preset after an impossible project",project,wantFull);
  load(p,impossible);if(!reaches(p,state,1.f))fault("an impossible preset does not show Rejected");
  load(p,light);same("a good preset after an impossible one",p,wantLight);
  std::printf("Projects and presets: %d faults\n",faults);
  return faults==0;
 }
};

namespace {
// A song at the pace of the host: lanes that never rest, whole states that arrive between them, and what the output does meanwhile.
class Timeline {
 using Field=synthyboy::plugin::BandParameter;
 using Clock=std::chrono::steady_clock;
 static constexpr double pi=3.14159265358979323846,fs=44100,amplitude=.1;
 AEffect& p;Clock::time_point next=Clock::now();double phase=0;bool good=true;
 void fault(const char* what){std::fprintf(stderr,"Timeline: %s\n",what);good=false;}
 void set(Field f,double plain,synthyboy::dsp::BandConfig b={}){
  if(f==Field::Gain)b.gain=plain;else if(f==Field::Frequency)b.frequency=plain;else b.q=plain;
  p.setParameter(&p,bandHostIndex(0,std::size_t(f)),float(*BandBinding::read(b,f)));
 }
 void adv(AdvIndex i,float plain){p.setParameter(&p,advIndex(i),advNorm(i,plain));}
 static float outputNorm(double db){using namespace synthyboy::dsp::output_parameters;return float((db-outputGainMin)/(outputGainMax-outputGainMin));}
 // One block of a sine (hz > 0) or of a constant, in real time. Appends the left output.
 void play(std::vector<float>* out,double hz=0,int frames=block){
  std::vector<float> c(std::size_t(frames)*4);float* io[]={c.data(),c.data()+frames,c.data()+2*frames,c.data()+3*frames};
  for(int i=0;i<frames;++i){io[0][i]=io[1][i]=float(hz>0?amplitude*std::sin(phase):amplitude);phase=std::fmod(phase+2*pi*hz/fs,2*pi);}
  next=std::max(next+std::chrono::nanoseconds(std::int64_t(frames*1e9/fs)),Clock::now()-20ms);std::this_thread::sleep_until(next);
  p.processReplacing(&p,io,io+2,frames);
  for(int i=0;i<frames;++i)if(!std::isfinite(io[2][i])){fault("output is not finite");break;}
  if(out)out->insert(out->end(),io[2],io[2]+frames);
 }
 void run(int blocks,double hz=0){for(int i=0;i<blocks;++i)play(nullptr,hz);}
 // Peak above `corner`, 48 dB/oct: what a step leaves behind, far from the tone. In dB below the loudest sample.
 static double splatter(std::vector<double> x,double corner){
  double top=0;for(double v:x)top=std::max(top,std::abs(v));
  const double w=2*pi*corner/fs,c=std::cos(w);
  for(const double q:{.5098,.6013,.9,2.5629}){
   const double a=std::sin(w)/(2*q),a0=1+a;double x1=0,x2=0,y1=0,y2=0;
   for(double& v:x){const double y=((1+c)/2*(v-2*x1+x2)+2*c*y1-(1-a)*y2)/a0;x2=x1;x1=v;y2=y1;y1=y;v=y;}
  }
  double rest=0;for(std::size_t i=4096;i<x.size();++i)rest=std::max(rest,std::abs(x[i]));
  return 20*std::log10(std::max(rest,1e-12)/top);
 }
 // The gain of a bell follows a lane with a new value in every block, +12 to -12 dB in 1.5 dB steps and then from end to end. The tone stands on
 // the bell, so it gets louder and softer and nothing else. Beside it the same lane without smoothing.
 void smoothing(){
  for(const auto& [name,mode,dynamic]:{std::tuple{"Zero Latency",0.f,false},{"Zero Latency, dynamic",0.f,true},{"Natural Phase",1.f,false},{"Linear 4095",2.f,false}}){
   transportPlays=false;adv(PhaseMode,mode);
   p.setParameter(&p,enabledDynamic(),dynamic?1.f:0.f);run(60,100);if(!reaches(p,advIndex(AdvState),0))return fault(name);
   transportPlays=true;run(40,100);
   for(const int lane:{0,1,2,3,4}){
    const double tone=lane==2?1000:100;
    set(Field::Frequency,tone);set(Field::Gain,lane==2?12:0);run(80,tone);
    std::vector<float> out;std::vector<double> hard,heard;double angle=0;
    for(int b=0;b<400;++b){
     const double step=std::abs(b%32-16)/16.;   // 1 .. 0 .. 1
     const double db=lane==0||lane==3?24*step-12:lane==2?12:b%2?12:-12;
     if(lane>2)p.setParameter(&p,outputGain,outputNorm(db));
     else if(lane==2)set(Field::Frequency,250*std::pow(16.,step));else set(Field::Gain,db);
     play(&out,tone);
     if(lane!=2)for(int i=0;i<block;++i){hard.push_back(std::pow(10.,db/20)*std::sin(angle));angle+=2*pi*tone/fs;}
    }
    heard.assign(out.begin(),out.end());const double corner=lane==2?8000:2000,rest=splatter(heard,corner);
    p.setParameter(&p,outputGain,outputNorm(0));
    if(lane!=2)std::printf("%-22s %-26s above 2 kHz %6.1f dB, without smoothing %6.1f dB\n",name,std::array{"Gain, 1.5 dB steps","Gain, 12 to -12 dB","","Output Gain, 1.5 dB steps","Output Gain, 12 to -12 dB"}[std::size_t(lane)],rest,splatter(hard,corner));
    else std::printf("%-22s %-26s above 8 kHz %6.1f dB\n",name,"Freq, 250 Hz to 4 kHz",rest);
    std::fflush(stdout);worst_=std::max(worst_,rest);
   }
  }
  p.setParameter(&p,enabledDynamic(),0.f);transportPlays=false;adv(PhaseMode,0);run(80);transportPlays=true;
 }
 static int enabledDynamic(){static const int index=[]{const auto t=hostParams();for(std::size_t i=0;i<t.size();++i)if(t[i].id=="DYNAMIC_enabled")return int(i);return -1;}();return index;}
 double worst_=-200;
 // The Output Gain lane runs on while a stored state, a program, Undo and the other side arrive. Every sample must lie between two values the lane
 // has had in the last blocks, or near 0 while the output fades.
 void recalls(){
  run(40);void* data=nullptr;
  p.setParameter(&p,outputGain,outputNorm(6));set(Field::Gain,3);run(200);   // the stored state is louder than the whole lane
  const auto size=p.dispatcher(&p,effGetChunk,0,0,&data,0);const std::vector<char> saved(static_cast<char*>(data),static_cast<char*>(data)+size);
  const auto level=[](double db){return amplitude*std::pow(10.,db/20);};
  const char* names[]{"no change","stored state","program","Undo","side B","side A","reset"};
  for(int what=0;what<7;++what){
   std::vector<float> out;double db=-3;float written=0;
   const auto lane=[&](int b){db=-3-9*std::abs(b%64-32)/32.;if(b%4==0)p.setParameter(&p,outputGain,written=outputNorm(db));};
   for(int b=0;b<128;++b){lane(b);play(nullptr);}
   for(int b=0;b<256;++b){
    if(b==2){
     if(what==1)p.dispatcher(&p,effSetChunk,0,size,const_cast<char*>(saved.data()),0);
     if(what==2)p.dispatcher(&p,effSetProgram,0,programByName("Harshness Control"),nullptr,0);
     if(what==3)p.setParameter(&p,undo,1);
     if(what==4||what==5)p.setParameter(&p,actionHostBase+ActAbSlot,what==4?1.f:0.f);
     if(what==6){p.dispatcher(&p,effMainsChanged,0,0,nullptr,0);p.dispatcher(&p,effMainsChanged,0,1,nullptr,0);}
    }
    if(b==6&&what==3)p.setParameter(&p,undo,0);
    lane(b);play(&out);
   }
   std::size_t loud=0,low=0,last=0;
   for(std::size_t i=0;i<out.size();++i){
    if(out[i]>level(-3)*1.003){++loud;last=i;}
    if(out[i]<level(-12)*.9){++low;last=i;}
   }
   std::printf("Lane and %-14s louder than the lane %5.1f ms, softer %5.1f ms, settled after %5.1f ms\n",names[what],loud*1000/fs,low*1000/fs,last?double(last)*1000/fs-2*block*1000/fs:0.);std::fflush(stdout);
   run(8);if(p.getParameter(&p,outputGain)!=written)fault("the lane lost its last value");
   louder_=std::max(louder_,double(loud)*1000/fs);
  }
 }
 double louder_=0;
 // What a listener misses: from the last full sample to the next one.
 static std::size_t gap(const std::vector<float>& out,double level){
  std::size_t longest=0,since=0;for(std::size_t i=0;i<out.size();++i){if(std::abs(out[i]-level)<level*.01)since=i;else longest=std::max(longest,i-since);}return longest;
 }
 void mutes(){
  p.setParameter(&p,outputGain,outputNorm(0));set(Field::Gain,0);p.setParameter(&p,bandHostIndex(0,std::size_t(Field::Enabled)),0);
  struct Case {const char* name;float phase,quality,spectral,character,oversampling;};
  for(const Case& c:{Case{"Natural Phase",1,1,0,0,0},{"Linear 4095",2,1,0,0,0},{"Linear 16383",2,3,0,0,0},{"Spectral 8192",0,1,1,0,0},{"Warm 4x",0,1,0,2,2},{"Linear 16383, all",2,3,1,2,2},{"Zero Latency",0,1,0,0,0}}){
   transportPlays=true;run(60);
   adv(PhaseMode,c.phase);adv(PhaseQuality,c.quality);adv(SpectralEnabled,c.spectral);adv(SpectralFft,4);adv(SpectralRange,0);adv(OutCharacter,0);adv(OutOversampling,c.oversampling);
   std::vector<float> out;for(int b=0;b<150;++b)play(&out);
   const auto during=gap(out,amplitude);out.clear();
   transportPlays=false;transportKnown=true;const auto asked=Clock::now();double taken=-1;const int was=p.initialDelay;
   for(int b=0;b<1200;++b){play(&out);if(taken<0&&p.initialDelay!=was)taken=std::chrono::duration<double>(Clock::now()-asked).count();if(b>300&&p.getParameter(&p,advIndex(AdvState))==0)break;}
   run(4+p.initialDelay/block);const auto away=gap(out,amplitude);
   std::printf("STOP, %-18s delay %5d, before STOP %zu samples, after it %6zu samples = %5.1f ms beside the delay\n",c.name,p.initialDelay,during,away,(double(away)-p.initialDelay)*1000/fs);std::fflush(stdout);
   if(during>0)fault("a delay changed while the song played");
   if(away>std::size_t(p.initialDelay)+8*block)fault("the output stayed away too long after STOP");
   // The host prepares the effect again, as after a new buffer size.
   for(const int size:{256,block}){
    const auto from=Clock::now();
    p.dispatcher(&p,effMainsChanged,0,0,nullptr,0);p.dispatcher(&p,effSetBlockSize,0,size,nullptr,0);p.dispatcher(&p,effMainsChanged,0,1,nullptr,0);
    const double blocked=std::chrono::duration<double>(Clock::now()-from).count();
    out.clear();next=Clock::now();for(int b=0;b<(p.initialDelay+44100)/size;++b)play(&out,0,size);
    std::size_t first=0;while(first<out.size()&&std::abs(out[first]-amplitude)>=amplitude*.01)++first;
    std::printf("  prepared for %3d frames in %6.1f ms, full output after %6zu samples\n",size,blocked*1000,first);std::fflush(stdout);
    if(first>std::size_t(p.initialDelay)+std::size_t(fs*.06))fault("the output stayed away too long after prepare");
   }
  }
 }
public:
 explicit Timeline(AEffect& e):p(e){}
 bool test(){
  synthyboy::dsp::BandConfig bell;bell.frequency=100;bell.gain=0;bell.q=1;
  for(const auto f:{Field::Type,Field::Frequency,Field::Gain,Field::Q})p.setParameter(&p,bandHostIndex(0,std::size_t(f)),float(*BandBinding::read(bell,f)));
  p.setParameter(&p,bandHostIndex(0,std::size_t(Field::Enabled)),1.f);
  transportKnown=true;transportPlays=true;run(60);
  if(enabledDynamic()<0)fault("no dynamics switch");
  smoothing();if(worst_>-75)fault("a lane is heard as steps");
  recalls();if(louder_>40)fault("a recall held the lane up");   // a program's own value stands until the lane writes again
  mutes();
  transportPlays=transportKnown=false;
  return good;
 }
};
}   // namespace

int main(int argc,char** argv){
 if(argc<3)return 2;
 std::array<int,completeHostParamTotal> counts{};
 const bool lists=std::strcmp(argv[2],"lists")==0,buttons=std::strcmp(argv[2],"bands")==0,slopes=std::strcmp(argv[2],"slopes")==0,dynamic=std::strcmp(argv[2],"dynamic")==0,every=std::strcmp(argv[2],"params")==0,knobs=std::strcmp(argv[2],"qlinks")==0,past=std::strcmp(argv[2],"history")==0,programs=std::strcmp(argv[2],"programs")==0,delays=std::strcmp(argv[2],"delays")==0,recall=std::strcmp(argv[2],"recall")==0;   // cases that run as tests of their own
 for(int i=3;i<argc;++i){
  int target=0,count=0;
  if(std::sscanf(argv[i],"Parameter %d:%d",&target,&count)!=2||target<0||target>=completeHostParamTotal)return 2;
  counts[target]=count;
 }
 char address[32];std::snprintf(address,sizeof address,"%llx",static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&workerFault)));
 setenv("SYNTHYBOYEQ_TEST_FAULT",address,1);
 void* module=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
 if(!module){std::fprintf(stderr,"%s\n",dlerror());return 2;}
 auto entry=reinterpret_cast<AEffect*(*)(audioMasterCallback)>(dlsym(module,"VSTPluginMain"));
 auto* p=entry?entry(host):nullptr;
 if(!p){std::fprintf(stderr,"Cannot instantiate the EQ module\n");dlclose(module);return 2;}
 p->dispatcher(p,effOpen,0,0,nullptr,0);
 const bool valid=p->numParams==completeHostParamTotal&&p->numInputs==2&&p->numOutputs==2&&p->processReplacing;
 bool passed=false;
 if(valid){
  p->dispatcher(p,effSetSampleRate,0,0,nullptr,44100);
  p->dispatcher(p,effSetBlockSize,0,block,nullptr,0);
  p->dispatcher(p,effMainsChanged,0,1,nullptr,0);
  passed=std::strcmp(argv[2],"timeline")==0?Timeline(*p).test():recall?Recall(*p,entry).test():delays?delaysMatchTheReport(*p):programs?programsLoad(*p):past?historyOutlivesRebuilds(*p):every?EveryParameter(*p).test():knobs?knobsFollowTheView(*p):buttons?viewButtons(*p)&&bandButtons(*p):slopes?stoppedLimiter(*p)&&stoppedSlopes(*p):dynamic?DynamicPage(*p).run():lists?listsApplyTheirRows(*p,counts):unitsReachHost(*p)&&exerciseState(*p)&&phaseEditsNeverStick(*p)&&blockSizeKeepsState(*p)&&workerRecovers(*p)&&exercise(*p)&&selectedEditsRepaintStableSlot(*p)&&aliasEditsAreRecordable(*p)&&unusedValuesStay(*p);
  p->dispatcher(p,effMainsChanged,0,0,nullptr,0);
 }else std::fprintf(stderr,"Unexpected parameter count or audio interface\n");
 p->dispatcher(p,effClose,0,0,nullptr,0);
 dlclose(module);
 return passed?0:1;
}

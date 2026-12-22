// Drive the native module through the SDK ABI. This verifies host writes and
// notifications, not the physical touchscreen's delivery of repeated taps.
#include <mpc_vst2_abi.h>
#include <SDKAdapter/ChoiceListTargets.h>
#include <SDKAdapter/HostView.h>
#include <SDKAdapter/HostActions.h>
#include <SDKAdapter/HostAdvanced.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <dlfcn.h>
#include <thread>
#include <vector>

namespace {
using namespace synthyboy::mpc;
using namespace std::chrono_literals;
constexpr int flag=viewIndex(ViewList);
constexpr int block=128;
std::atomic<int> closes{0};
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
std::atomic<float> publishedType{-1.f},publishedFreq{-1.f};

VstIntPtr host(AEffect* p,VstInt32 op,VstInt32 index,VstIntPtr,void*,float value){
 if(op==audioMasterAutomate&&(index==sixthType||index==sixthFreq)){
  p->setParameter(p,index,value);
  if(index==sixthType)publishedType=value;
  else publishedFreq=value;
 }
 if(op==audioMasterAutomate&&index==flag&&value==0)++closes;
 if(op==audioMasterAutomate&&index>=undo&&index<=redo&&value==0)++historyAcks[index-undo];
 if(op==audioMasterAutomate&&index==deleteBand&&value==0)++deleteAcks;
 if(op==audioMasterAutomate&&index>=captureSource&&index<=clear&&value==0)++acknowledgements[index-captureSource];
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

bool closed(AEffect& p,int previous){
 const auto deadline=std::chrono::steady_clock::now()+2s;
 while(closes.load()==previous&&std::chrono::steady_clock::now()<deadline)processBlock(p);
 return closes.load()==previous+1&&p.getParameter(&p,flag)==0;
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

bool audioMatches(AEffect& p,float gainDb){
 const float expected=.125f*std::pow(10.f,gainDb/20.f);
 const auto deadline=std::chrono::steady_clock::now()+2s;
 do{
  if(std::abs(processBlock(p,.125f)-expected)<1e-4f)return true;
 }while(std::chrono::steady_clock::now()<deadline);
 std::fprintf(stderr,"Output gain %g dB never reached audio\n",gainDb);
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

bool clearListenWithGainEdit(AEffect& p,float initial,float boosted){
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

bool restoreV1Output(AEffect& p,float initial){
 // An SDK v1 chunk stored just a plain IEEE-754 value, with no trailer.
 constexpr char id[]="OUTPUT_outputGainDb";
 std::vector<unsigned char> chunk={'M','P','C','P',1,0,0,0,1,0,0,0,sizeof id-1};
 chunk.insert(chunk.end(),id,id+sizeof id-1);
 // This backing SDK parameter has a unit-interval plain range.
 std::uint32_t bits=0;std::memcpy(&bits,&initial,sizeof bits);
 for(unsigned shift=0;shift<32;shift+=8)chunk.push_back(static_cast<unsigned char>(bits>>shift));
 const auto restored=p.dispatcher(&p,effSetChunk,0,chunk.size(),chunk.data(),0);
 if(!restored||std::abs(p.getParameter(&p,outputGain)-initial)>1e-6f){
  std::fprintf(stderr,"SDK v1 chunk result %ld, gain %g (expected %g)\n",long(restored),p.getParameter(&p,outputGain),initial);
  return false;
 }
 return audioMatches(p,0);
}

bool restoredActionIsInert(AEffect& p){
 constexpr int enabled=bandHostIndex(0,std::size_t(synthyboy::plugin::BandParameter::Enabled));
 p.setParameter(&p,enabled,1.f);
 for(int i=0;i<32;++i)processBlock(p);
 const auto before=deleteAcks.load();
 for(const unsigned char version:{1,2}){
  constexpr char id[]="act_band_delete";
  std::vector<unsigned char> chunk={'M','P','C','P',version,0,0,0,1,0,0,0,sizeof id-1};
  chunk.insert(chunk.end(),id,id+sizeof id-1);
  chunk.insert(chunk.end(),{0,0,128,63}); // plain true
  if(version==2)chunk.insert(chunk.end(),{0,0,128,63,0,0,0,0}); // normalized true, empty SDK trailer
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
 if(!clearListenWithGainEdit(p,initial,boosted))return false;
 // Capture a known persisted gain and transient flags in a real SDK chunk.
 // State loading is asynchronous because the worker must quiesce at audio boundaries.
 p.setParameter(&p,flag,1.f/(choiceListSteps-1));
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
 p.setParameter(&p,flag,0);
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
 const auto before=closes.load();
 if(!p.dispatcher(&p,effSetChunk,0,chunk.size(),chunk.data(),0)||
    !closed(p,before)||p.getParameter(&p,listen)!=0||p.getParameter(&p,capture)!=0||
    p.getParameter(&p,outputGain)!=boosted||p.getParameter(&p,firstSlope)!=tiltUp||
    p.getParameter(&p,lastSlope)!=tiltDown||!audioMatches(p,6)){
  std::fprintf(stderr,"SDK chunk did not restore persisted gain and clear transient flags\n");
  return false;
 }
 const auto flat=slotNorm(FlatTiltSlope,0.f);
 if(!restoreV1Output(p,initial)||p.getParameter(&p,firstSlope)!=flat||p.getParameter(&p,lastSlope)!=flat){
  std::fprintf(stderr,"Legacy SDK chunk failed validation: first/last tilt %g/%g (expected %g)\n",p.getParameter(&p,firstSlope),p.getParameter(&p,lastSlope),flat);
  return false;
 }
 if(!restoredActionIsInert(p)){
  std::fprintf(stderr,"A serialized Delete Band pulse escaped into the live host bank\n");
  return false;
 }
 std::printf("SDK impulse latency, Undo/Redo, chunk restore, pre-reset action isolation, transient reset and truncation checks passed\n");
 return true;
}

bool exercise(AEffect& p,const std::array<int,viewHostTotal>& counts){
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
 int rows=0;
 for(int k=1;k<=choiceListCount;++k){
  const int target=choiceListTargets[k-1];
  const float open=float(k)/(choiceListSteps-1);
  if(target<0||target>=viewHostTotal||counts[target]<2){
   std::fprintf(stderr,"List %d has no choice labels for parameter %d\n",k,target);
   return false;
  }
  // Start with an explicit same-value write. Reopen immediately after each
  // close, then sweep the radio steps including the first and last values.
  for(int row=-1;row<counts[target];++row){
   const auto before=closes.load();
   const float value=row<0?p.getParameter(&p,target):float(row)/(counts[target]-1);
   p.setParameter(&p,flag,open);
   if(row<0)for(int i=0;i<6;++i)processBlock(p);
   if(p.getParameter(&p,flag)!=open||closes.load()!=before){
    std::fprintf(stderr,"Premature close of list %d before row %d\n",k,row);
    return false;
   }
   p.setParameter(&p,target,value);
   const bool notified=closed(p,before);
   const float actual=p.getParameter(&p,target);
   if(!notified||!std::isfinite(actual)||std::abs(actual-value)>1e-5f){
    std::fprintf(stderr,"List %d row %d target %d expected %g got %g, close %d\n",k,row,target,value,actual,int(notified));
    return false;
   }
   if(row>=0)++rows;
  }
 }
 // Restore a real SDK chunk saved with the panel open. No row write should
 // be needed for the transient flag to be cleared and reported to the host.
 p.setParameter(&p,flag,1.f/(choiceListSteps-1));
 void* data=nullptr;
 const auto size=p.dispatcher(&p,effGetChunk,0,0,&data,0);
 if(size<=0||!data)return false;
 p.setParameter(&p,flag,0);
 const auto before=closes.load();
 if(!p.dispatcher(&p,effSetChunk,0,size,data,0)||!closed(p,before)){
  std::fprintf(stderr,"Restoring the open-list chunk did not dismiss the panel\n");
  return false;
 }
 std::printf("%d list panels, %d rows, %d repeated writes and one state reset passed\n",choiceListCount,rows,choiceListCount);
 return true;
}
}

int main(int argc,char** argv){
 if(argc<3)return 2;
 std::array<int,viewHostTotal> counts{};
 for(int i=2;i<argc;++i){
  int target=0,count=0;
  if(std::sscanf(argv[i],"Parameter %d:%d",&target,&count)!=2||target<0||target>=viewHostTotal)return 2;
  counts[target]=count;
 }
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
  passed=exerciseState(*p)&&exercise(*p,counts)&&selectedEditsRepaintStableSlot(*p);
  p->dispatcher(p,effMainsChanged,0,0,nullptr,0);
 }else std::fprintf(stderr,"Unexpected parameter count or audio interface\n");
 p->dispatcher(p,effClose,0,0,nullptr,0);
 dlclose(module);
 return passed?0:1;
}

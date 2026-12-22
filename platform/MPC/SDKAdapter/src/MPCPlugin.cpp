// Fixed-slot EQ effect with a stable latency budget using the official SDK.
// SDK atomics are the host-request mailbox; PresetManager owns accepted configuration.
// The selected-band controls mirror stable per-slot host parameters.
#include "mpc_plugin.h"
#include <SDKAdapter/ChunkValidation.h>
#include <SDKAdapter/StereoAudioIO.h>
#include <SDKAdapter/BandBinding.h>
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/HostParams.h>
#include <SDKAdapter/HostControlChanges.h>
#include <SDKAdapter/HostValueText.h>
#include <SDKAdapter/AnalyzerMailbox.h>
#include <SDKAdapter/EQActions.h>
#include <SDKAdapter/ChoiceListClose.h>
#include <SDKAdapter/StoppedSwap.h>
#include <SDKAdapter/AutoGainMeasure.h>
#include <SDKAdapter/DevLog.h>
#include <SDKAdapter/PrepareGuard.h>
#include <SDKAdapter/DenormalScope.h>
#include <mutex>
#include <pthread.h>
#if defined(__linux__)
#include <sched.h>
#include <unistd.h>
#endif
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
#include <SDKAdapter/MpcKitAnalyzer.h>
#include <SDKAdapter/GraphHostEdit.h>
#include <SDKAdapter/GraphInteraction.h>
#endif
#include <atomic>
#include <thread>
#include <chrono>
#include <memory>
#include <vector>

#if SYNTHYBOYEQ_DEV_LOG
namespace {
// Runs when the host dlopen()s the module (before VSTPluginMain): opens the log, installs the crash hook, records the module base for the stripped backtrace.
struct DevLogLoad{
 DevLogLoad(){SBEQ_LOG_OPEN();SBEQ_LOAD_THREAD_MARK();SBEQ_LOG_MODULE_BASE();SBEQ_LOG(Info,"library loaded version=%d pid=%d",int(SYNTHYBOYEQ_VST_VERSION),int(getpid()));}
 ~DevLogLoad(){SBEQ_LOG(Info,"library unloaded");SBEQ_LOG_CLOSE();}   // previous crash handlers are restored: no signal may reach unmapped code
} devLogLoad;
}
#endif

class SynthyBoyEQ final : public mpc::Plugin {
 using Manager=synthyboy::plugin::PresetManager;
 using Config=synthyboy::plugin::PluginConfig;
 using Band=synthyboy::dsp::BandConfig;
 using Binding=synthyboy::mpc::BandBinding;
 using Field=synthyboy::plugin::BandParameter;
 static constexpr std::size_t slots=synthyboy::dsp::eq_parameters::capacity;
 static constexpr int fields=static_cast<int>(synthyboy::plugin::bandFieldCount);
 static constexpr int selectionIndex=static_cast<int>(synthyboy::mpc::pageHostBase+synthyboy::mpc::pageHostCount);
 static constexpr int proxyBase=selectionIndex+1;
 static_assert(selectionIndex==161,"Preserve host ABI");
 static_assert(synthyboy::mpc::actionHostBase==367,"The action block follows the 367 parameters of the first ABI");
 inline static thread_local const SynthyBoyEQ* refreshing_=nullptr;
 synthyboy::mpc::HostControlChanges controlChanges_;
 std::array<std::atomic<std::uint32_t>,fields+1> bandControlWrites_{};
 std::size_t selectedSlot()const noexcept{
  return static_cast<std::size_t>(std::lround(getNormalised(selectionIndex)*(slots-1)));
 }
 void refreshProxies(){
  const auto* previous=refreshing_;refreshing_=this;
  const auto slot=selectedSlot();
  for(int f=0;f<fields;++f){
   const auto value=getNormalised(synthyboy::mpc::bandHostIndex(slot,f));
   if(getNormalised(proxyBase+f)!=value)setNormalised(proxyBase+f,value);
  }
  for(std::size_t f=0;f<synthyboy::mpc::dynamicFieldCount;++f){
   const int proxy=synthyboy::mpc::dynamicProxyBase+int(f);
   const auto value=getNormalised(synthyboy::mpc::dynamicHostIndex(slot,f));
   if(getNormalised(proxy)!=value)setNormalised(proxy,value);
  }
  for(std::size_t f=0;f<synthyboy::mpc::extraFieldCount;++f){
   const int proxy=synthyboy::mpc::extraProxyBase+int(f);
   const auto value=getNormalised(synthyboy::mpc::extraHostIndex(slot,f));
   if(getNormalised(proxy)!=value)setNormalised(proxy,value);
  }
  for(int f=0;f<synthyboy::mpc::SlotCount;++f){
   const int proxy=synthyboy::mpc::slotProxyIndex(synthyboy::mpc::SlotIndex(f));
   const auto value=getNormalised(synthyboy::mpc::slotHostIndex(slot,synthyboy::mpc::SlotIndex(f)));
   if(getNormalised(proxy)!=value)setNormalised(proxy,value);
  }
  refreshing_=previous;
 }
 static int bandControlIndex(std::size_t slot,int field) noexcept {
  return field==fields?synthyboy::mpc::slotHostIndex(slot,synthyboy::mpc::FlatTiltSlope)
                      :synthyboy::mpc::bandHostIndex(slot,field);
 }
 void writeBandControlFromProxy(int field,int proxy){
  const auto slot=selectedSlot();
  const auto target=bandControlIndex(slot,field);
  const auto value=getNormalised(proxy);
  if(getNormalised(target)==value)return;
  setNormalised(target,value);
  bandControlWrites_[field].fetch_or(std::uint32_t{1}<<slot,std::memory_order_release);
 }
 void publishBandControlWrites(){
  // The EQ panel reads stable slot handles. A list or Q-Link still writes
  // its selected alias, so repaint the stable handle from the control worker.
  const auto* previous=refreshing_;refreshing_=this;
  for(int field=0;field<=fields;++field){
   auto changed=bandControlWrites_[field].exchange(0,std::memory_order_acq_rel);
   for(std::size_t slot=0;changed;++slot,changed>>=1)
    if(changed&1u)notifyHostParameterChanged(bandControlIndex(slot,field));
  }
  refreshing_=previous;
 }
 using AdvValues=synthyboy::mpc::AdvValues;
 using Extra2Values=synthyboy::mpc::Extra2Values;
 AdvValues readAdv()const noexcept{
  AdvValues values{};
  for(int i=0;i<synthyboy::mpc::AdvCount;++i)values[std::size_t(i)]=getNormalised(synthyboy::mpc::advBase+i);
  return values;
 }
 Extra2Values readExtras2()const noexcept{
  Extra2Values values{};
  for(std::size_t slot=0;slot<slots;++slot)for(int f=0;f<synthyboy::mpc::SlotCount;++f)
   values[slot][std::size_t(f)]=getNormalised(synthyboy::mpc::slotHostIndex(slot,synthyboy::mpc::SlotIndex(f)));
  return values;
 }
 using DynamicValues=synthyboy::mpc::DynamicHostValues;
 DynamicValues readDynamics()const noexcept{
  DynamicValues values{};
  for(std::size_t slot=0;slot<slots;++slot)for(std::size_t f=0;f<synthyboy::mpc::dynamicFieldCount;++f)
   values[slot][f]=getNormalised(synthyboy::mpc::dynamicHostIndex(slot,f));
  return values;
 }
 using LimiterValues=synthyboy::mpc::LimiterHostValues;
 LimiterValues readLimiter()const noexcept{
  LimiterValues values{};
  for(std::size_t i=0;i<values.size();++i)values[i]=getNormalised(synthyboy::mpc::limiterHostBase+int(i));
  return values;
 }
 using ExtraValues=synthyboy::mpc::ExtraHostValues;
 ExtraValues readExtras()const noexcept{
  ExtraValues values{};
  for(std::size_t slot=0;slot<slots;++slot)for(std::size_t f=0;f<synthyboy::mpc::extraFieldCount;++f)
   values[slot][f]=getNormalised(synthyboy::mpc::extraHostIndex(slot,f));
  return values;
 }
 using PageValues=synthyboy::mpc::PageHostValues;
 using HostValues=std::array<Binding::NormalizedBand,slots>;
 // manager_ is the object the control worker uses; the audio thread processes swap_.active(). They are the same object except in the short window
 // of a stopped-transport structural swap (next_ is then offered to audio, and the old manager_ is destroyed on acknowledgement).
 std::unique_ptr<Manager> manager_,next_;
 synthyboy::mpc::StoppedSwap<Manager> swap_;
 std::atomic<bool> stopped_{false};   // audio: the host reports a valid, not playing transport
 std::unique_ptr<synthyboy::mpc::AutoGainMeasure> measure_;
 synthyboy::mpc::StereoAudioIO io_;
 synthyboy::mpc::AnalyzerScene analyzer_;
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
 std::unique_ptr<synthyboy::mpc::AnalyzerOverlayInstance> overlay_=std::make_unique<synthyboy::mpc::AnalyzerOverlayInstance>();
 synthyboy::mpc::ChoiceListWatch& listWatch_=overlay_->listWatch;
 int overlaySlot_=-1;
#else
 synthyboy::mpc::ChoiceListWatch listWatch_;
#endif
 static constexpr int overlayIndex=proxyBase+fields;
 synthyboy::mpc::AnalyzerMailbox analyzerMailbox_;
 static constexpr int analyzerModeIndex=overlayIndex+1;
 static constexpr int matchBase=analyzerModeIndex+14;
 // Button releases can arrive before the control worker polls a pressed value.
 std::atomic<unsigned> matchPulses_{0};
 static constexpr unsigned matchPulseMask=(1u<<2)|(1u<<6)|(1u<<7);
 static_assert(matchBase==183,"Keep analyzer ABI stable");
 static_assert(matchBase+9==synthyboy::mpc::dynamicExtraBase,"Dynamic block follows the match block");
 using AnalyzerSettings=synthyboy::mpc::AnalyzerSettings;
 AnalyzerSettings readAnalyzerSettings()const noexcept{
  const auto n=[&](int i){return double(getNormalised(analyzerModeIndex+i));};
  AnalyzerSettings s;s.source=std::lround(n(1)*2);s.smoothing=n(2)*500;s.tilt=n(3)*12-6;s.range=36+n(4)*84;s.freeze=n(5)>=.5;s.peakHold=n(6)>=.5;s.bandsPerOctave=unsigned(1+std::lround(n(7)*5));s.speed=.125+n(8)*.875;s.palette=std::lround(n(9)*2);s.decay=n(10)*60;s.angle=.1+n(11)*.4;s.fftSize=1024u<<std::clamp(int(std::lround(n(12)*3)),0,3);s.window=static_cast<synthyboy::dsp::WindowFunction>(std::clamp(int(std::lround(n(13)*3)),0,3));
  const auto v=[&](synthyboy::mpc::ViewParam p){return double(getNormalised(synthyboy::mpc::viewIndex(p)));};
  s.rtaWeighting=unsigned(std::lround(v(synthyboy::mpc::AnaRtaWeighting)*2));s.rtaAverageMs=v(synthyboy::mpc::AnaRtaAverage)*2000;s.compare=unsigned(std::lround(v(synthyboy::mpc::AnaCompare)*2));return s;
 }
 // Graph view of the toolbar (HostView.h): the overlay reads no host parameters, so the worker publishes this in every frame.
 synthyboy::mpc::GraphView readView(std::uint32_t selected)const noexcept{
  namespace m=synthyboy::mpc;
  m::GraphView v;
  const auto choice=[&](m::ViewParam p,int count){return std::clamp(int(std::lround(double(getNormalised(m::viewIndex(p)))*(count-1))),0,count-1);};
  const auto on=[&](m::ViewParam p){return getNormalised(m::viewIndex(p))>=.5f;};
  v.rangeDb=m::viewRanges[choice(m::ViewRange,4)];v.zoom=m::viewZooms[choice(m::ViewZoom,7)];v.pan=double(getNormalised(m::viewIndex(m::ViewPan)));
  v.piano=on(m::ViewPiano);v.sketch=on(m::ViewSketch);v.fullscreen=on(m::ViewFullscreen);v.multi=on(m::ViewMulti);v.spectrum=on(m::ViewSpectrum);v.keys=on(m::ViewKeys);
  v.scaleRoot=choice(m::ViewScaleRoot,12);v.scaleMask=m::scaleMask(choice(m::ViewScale,m::scaleCount),v.scaleRoot);
  v.selected=selected;return v;
 }
 void publishAnalyzer(){
  SBEQ_STACK("publishAnalyzer");
  // The frame (364 KB) is written straight into the mailbox slot: never a stack object or a returned temporary.
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
  if(!overlay_)return;
  auto& mailbox=overlay_->mailbox;
#else
  auto& mailbox=analyzerMailbox_;
#endif
  auto& frame=mailbox.beginWrite();
  analyzer_.snapshotInto(frame);
  frame.mode=static_cast<synthyboy::mpc::AnalyzerMode>(std::clamp(int(std::lround(getNormalised(analyzerModeIndex)*6)),0,6));
  mailbox.commit();
 }
 std::thread worker_;
 std::atomic<bool> stop_{false};
 // Teardown / rebuild hand-off with process(), the configuration the engine was built for, and the deferred rebuild thread (see prepare()).
 synthyboy::mpc::ProcessGate gate_;
 std::atomic<double> builtSr_{0};
 std::atomic<std::size_t> builtBlock_{0};
 std::atomic<std::uintptr_t> audioThread_{0};   // pthread_self() of the last process() caller
 std::atomic<double> pendingSr_{0};
 std::atomic<int> pendingBlock_{0};
 std::atomic<bool> rebuildRequested_{false};
 std::atomic<bool> rebuildStop_{false};
 std::mutex prepareMutex_;
 std::thread rebuildThread_;
 enum class ResetPhase:unsigned {Idle,Requested,Quiescent};
 std::atomic<ResetPhase> resetPhase_{ResetPhase::Idle};
 std::atomic<double> fs_{48000};
 double currentFs()const noexcept{return fs_.load(std::memory_order_acquire);}
 static mpc::PluginInfo makeInfo(){
  mpc::PluginInfo i;i.name="SynthyBoyEQ";i.vendor="SynthyBoy";
  i.uniqueId=MPC_FOURCC('S','B','E','Q');i.version=SYNTHYBOYEQ_VST_VERSION;
  i.isInstrument=false;i.numInputs=2;i.numOutputs=2;i.tailSamples=0;
  // The rate of this product is fixed (44100): the default latency is in the effect from the start (AEffect::initialDelay), so prepare has nothing to announce.
  i.latencySamples=static_cast<int>(synthyboy::mpc::latencyBudget(44100.,synthyboy::plugin::AdvancedConfig{}));
  return i;
 }
 // Latency changes are told to the host only when the value differs, and never from the audio thread (audioMasterIOChanged).
 void reportLatency(int samples){if(samples!=info().latencySamples)setLatency(samples);}
 static void dropRealtimePolicy(){
  // A thread created from an audio thread inherits its real-time policy and affinity: the plugin's own threads run as normal threads.
#if defined(__linux__)
  sched_param param{};param.sched_priority=0;
  const int policy=pthread_setschedparam(pthread_self(),SCHED_OTHER,&param);
  cpu_set_t set;CPU_ZERO(&set);
  const long cpus=sysconf(_SC_NPROCESSORS_CONF);
  for(long i=0;i<cpus&&i<CPU_SETSIZE;++i)CPU_SET(i,&set);
  const int affinity=sched_setaffinity(0,sizeof set,&set);
  SBEQ_LOG(Info,"thread scheduling reset: SCHED_OTHER rc=%d all-cpu affinity rc=%d",policy,affinity);
  (void)policy;(void)affinity;
#endif
 }
 bool onAudioThread()const noexcept{return audioThread_.load(std::memory_order_relaxed)==(std::uintptr_t)pthread_self();}
 void stopWorker()noexcept{stop_.store(true,std::memory_order_release);if(worker_.joinable())worker_.join();}
 Binding::NormalizedBand readValues(std::size_t slot)const noexcept{
  Binding::NormalizedBand values{};
  for(int f=0;f<fields;++f)values[f]=getNormalised(synthyboy::mpc::bandHostIndex(slot,f));
  return values;
 }
 HostValues readHost()const noexcept{
  HostValues values{};
  for(std::size_t s=0;s<slots;++s)values[s]=readValues(s);
  return values;
 }
 bool applyValues(Config& next,const HostValues& values,const HostValues* previous=nullptr)const noexcept{
  for(std::size_t s=0;s<slots;++s){
   if(previous&&values[s]==(*previous)[s])continue;
   auto b=Binding::decode(next.bands[s].value_or(Band{}),values[s],currentFs());
   if(!b)return false;
   next.bands[s]=*b;
  }
  return true;
 }
 PageValues readPages()const noexcept{
  PageValues values{};for(std::size_t i=0;i<values.size();++i)values[i]=getNormalised(static_cast<int>(synthyboy::mpc::pageHostBase+i));return values;
 }
 // Dynamic configs are rebuilt from the seven host values, so the extras (slope, detector, mode ...) follow every rebuild.
 static bool applyDynamicAll(Config& next,const DynamicValues& dynamics,const ExtraValues& extras,const Extra2Values& extras2){
  return synthyboy::mpc::applyDynamicHost(next,dynamics)&&synthyboy::mpc::applyExtraHost2(next,extras,extras2);
 }
 // Thread entry: an exception must never reach std::terminate (it would take the host process down).
 void run(HostValues last,PageValues lastPages,DynamicValues lastDynamics,LimiterValues lastLimiter,ExtraValues lastExtras,Extra2Values lastExtras2,AdvValues lastAdv,std::optional<synthyboy::mpc::Structural> rejected,double measuredDb){
  try{runLoop(last,lastPages,lastDynamics,lastLimiter,lastExtras,lastExtras2,lastAdv,rejected,measuredDb);}
  catch(const std::exception& e){SBEQ_LOG(Error,"control worker: exception %s, worker ends",e.what());(void)e;}
  catch(...){SBEQ_LOG(Error,"control worker: unknown exception, worker ends");}
 }
 void runLoop(HostValues last,PageValues lastPages,DynamicValues lastDynamics,LimiterValues lastLimiter,ExtraValues lastExtras,Extra2Values lastExtras2,AdvValues lastAdv,std::optional<synthyboy::mpc::Structural> rejected,double measuredDb){
  dropRealtimePolicy();SBEQ_THREAD_INIT();SBEQ_HOOK_CHECK("worker start");SBEQ_STACK("control worker run entry");SBEQ_LOG(Info,"control worker started");[[maybe_unused]] int sbeqIter=0;
  namespace mpcns=synthyboy::mpc;
  const auto readParameter=[this](int index){return getNormalised(index);};
  mpcns::HostControlChanges::Reader hostControls(readParameter);
  bool replay=false;
  bool curveDirty=true;
  // Toolbar actions (agent recommendation): edge-triggered on the control thread, never in the audio thread.
  // Baselines are taken from the values present at start / after a state load, so a restored value is never executed.
  const auto actionIndex=[](int a){return mpcns::actionHostBase+a;};
  std::array<float,mpcns::ActionCount> actionLast{};
  const auto rebaseActions=[&]{
   for(int a=0;a<mpcns::ActionCount;++a)actionLast[a]=getNormalised(actionIndex(a));
   for(int a:{mpcns::ActUndo,mpcns::ActRedo,mpcns::ActAbCopy,mpcns::ActBandAdd,mpcns::ActBandDelete,mpcns::ActBandDuplicate,mpcns::ActBandSplit,mpcns::ActSolo}){
    if(actionLast[a]>=.5f){setNormalised(actionIndex(a),0);notifyHostParameterChanged(actionIndex(a));actionLast[a]=0;}
   }
  };
  rebaseActions();
  unsigned abSlot=unsigned(std::lround(getNormalised(actionIndex(mpcns::ActAbSlot))));
  bool lastMono=getNormalised(actionIndex(mpcns::ActMono))>=.5f;
  std::size_t soloSlot=slots,listenSlot=slots;
  bool reassert=false;       // a rebuilt engine forgets solo / listen: they are sent again
  bool reassertSolo=false,reassertListen=false;
  bool swapInFlight=false;   // a structural swap was offered to the audio thread and is not acknowledged yet
  bool capturing=false;      // auto gain measurement running
  std::optional<synthyboy::mpc::Structural> offered;
  const auto setFlag=[&](int a,bool on){const float v=on?1.f:0.f;setNormalised(actionIndex(a),v);notifyHostParameterChanged(actionIndex(a));actionLast[a]=v;};
  const auto hostSettled=[&]{return readHost()==last&&readPages()==lastPages&&readDynamics()==lastDynamics&&readLimiter()==lastLimiter&&readExtras()==lastExtras&&readExtras2()==lastExtras2&&!mpcns::advLiveDiffers(readAdv(),lastAdv);};
  const auto put=[&](int index,float value){if(getNormalised(index)!=value){setNormalised(index,value);notifyHostParameterChanged(index);}};
  put(mpcns::advIndex(mpcns::OutAutoGainCapture),0.f);put(mpcns::advIndex(mpcns::SidechainListen),0.f);   // transient: a flag stored in a project is never executed
  for(const auto a:{synthyboy::mpc::ActZoomIn,synthyboy::mpc::ActZoomOut,synthyboy::mpc::ActChipPrev,synthyboy::mpc::ActChipNext,synthyboy::mpc::ViewSketch,synthyboy::mpc::ViewList})put(synthyboy::mpc::viewIndex(a),0.f);
  const auto resetMatchActions=[&]{
   matchPulses_.store(0,std::memory_order_release);
   for(int i:{0,1,2,6,7})put(matchBase+i,0.f);
  };
  resetMatchActions();
  const auto cancelFit=[&]{return stop_.load(std::memory_order_acquire)||resetPhase_.load(std::memory_order_acquire)!=ResetPhase::Idle;};
  bool displayUpdatePending=false;
  bool advDisplayDirty=true;
  // Display parameters (plugin to host): applied latency and its breakdown, applied / pending / rejected state, auto gain value.
  const auto refreshAdvDisplay=[&]{
   const auto& s=manager_->state();
   const auto info=mpcns::latencyBreakdown(s.advanced,manager_->latency());
   const auto toNorm=[&](mpcns::AdvIndex i,double v){return mpcns::advNorm(i,float(v));};
   put(mpcns::advIndex(mpcns::AdvLatency),toNorm(mpcns::AdvLatency,double(info.total)));
   put(mpcns::advIndex(mpcns::AdvLatencyMs),toNorm(mpcns::AdvLatencyMs,1000.*double(info.total)/currentFs()));
   put(mpcns::advIndex(mpcns::AdvLatencyPhase),toNorm(mpcns::AdvLatencyPhase,double(info.phase)));
   put(mpcns::advIndex(mpcns::AdvLatencySpectral),toNorm(mpcns::AdvLatencySpectral,double(info.spectral)));
   put(mpcns::advIndex(mpcns::AdvLatencyCharacter),toNorm(mpcns::AdvLatencyCharacter,double(info.character)));
   put(mpcns::advIndex(mpcns::AdvLatencyOther),toNorm(mpcns::AdvLatencyOther,double(info.other)));
   put(mpcns::advIndex(mpcns::OutAutoGainDb),toNorm(mpcns::OutAutoGainDb,s.output.autoGainDb));
   hostControls.update(controlChanges_,readParameter);
   const auto& requested=hostControls.snapshot();
   const auto request=mpcns::structuralFrom(requested.adv);
   const bool pending=request!=mpcns::structuralOf(s.advanced)||mpcns::slopeRequestPending(s,requested.extras2);
   const float state=pending?(rejected&&*rejected==request?2.f:1.f):0.f;
   put(mpcns::advIndex(mpcns::AdvState),mpcns::advNorm(mpcns::AdvState,state));
  };
  // Graph view: multi-select model (BandSelection, control thread), zoom / chip / sketch flags and the chip page that follows the selected band.
  synthyboy::dsp::BandSelection selection;
  std::uint32_t selMask=0;
  std::size_t lastSelected=slots;
  bool lastMulti=false;
  namespace mpcv=synthyboy::mpc;
  const auto isMulti=[&]{return getNormalised(mpcv::viewIndex(mpcv::ViewMulti))>=.5f;};
  const auto invalidateBank=[&]{
   selection.invalidateAll(manager_->state().bands);
   selMask=0;lastSelected=slots;lastMulti=false;
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   overlay_->graphEdits.invalidate();
#endif
  };
  // Publish the canonical state (after undo/redo/recall) to the stable host parameters.
  const auto publish=[&](bool replaceBank=true){
   if(replaceBank)invalidateBank();
   mpcns::HostSnapshot snap;snap.bands=last;snap.pages=lastPages;snap.dynamics=lastDynamics;snap.limiter=lastLimiter;snap.extras=lastExtras;snap.extras2=lastExtras2;snap.adv=lastAdv;
   mpcns::encodeState(manager_->state(),currentFs(),snap);
   for(std::size_t s=0;s<slots;++s){
    for(int f=0;f<fields;++f)if(snap.bands[s][f]!=last[s][f])put(mpcns::bandHostIndex(s,f),snap.bands[s][f]);
    for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)if(snap.dynamics[s][f]!=lastDynamics[s][f])put(mpcns::dynamicHostIndex(s,f),snap.dynamics[s][f]);
    for(std::size_t f=0;f<mpcns::extraFieldCount;++f)if(snap.extras[s][f]!=lastExtras[s][f])put(mpcns::extraHostIndex(s,f),snap.extras[s][f]);
    for(int f=0;f<mpcns::SlotCount;++f)if(snap.extras2[s][f]!=lastExtras2[s][f])put(mpcns::slotHostIndex(s,mpcns::SlotIndex(f)),snap.extras2[s][f]);
   }
   for(int i=0;i<mpcns::AdvCount;++i)if(snap.adv[i]!=lastAdv[i])put(mpcns::advBase+i,snap.adv[i]);
   for(std::size_t i=0;i<snap.pages.size();++i)if(snap.pages[i]!=lastPages[i])put(int(mpcns::pageHostBase+i),snap.pages[i]);
   for(std::size_t i=0;i<snap.limiter.size();++i)if(snap.limiter[i]!=lastLimiter[i])put(mpcns::limiterHostBase+int(i),snap.limiter[i]);
   last=snap.bands;lastPages=snap.pages;lastDynamics=snap.dynamics;lastLimiter=snap.limiter;lastExtras=snap.extras;lastExtras2=snap.extras2;lastAdv=snap.adv;
   if(lastMono!=snap.mono){lastMono=snap.mono;setFlag(mpcns::ActMono,lastMono);}
   curveDirty=true;refreshProxies();displayUpdatePending=true;
  };
  // Bank edits (add / delete / duplicate / split) stage against the accepted host values and commit as one transaction.
  const auto commitBank=[&](const mpcns::HostBank& bank,std::size_t target,bool replaceAll=false,bool focus=true)->bool{
   if(!hostSettled())return false;
   auto next=manager_->state();
   if(!applyValues(next,bank.bands,&last))return false;
   // A factory slot is still occupied in the fixed host array. Reusing its
   // old id would redirect an in-flight gesture to the newly created band.
   if(replaceAll){for(auto& b:next.bands)if(b)b->id=0;}
   else if(auto& b=next.bands[target])b->id=0;
   if(!(applyDynamicAll(next,bank.dynamics,bank.extras,bank.extras2)&&mpcns::applyAutoGain(next,lastAdv,currentFs(),measuredDb)&&hostSettled()&&manager_->commitLivePadded(next)))return false;
   if(replaceAll)invalidateBank();
   for(std::size_t s=0;s<slots;++s){
    for(int f=0;f<fields;++f)if(bank.bands[s][f]!=last[s][f])put(mpcns::bandHostIndex(s,f),bank.bands[s][f]);
    for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)if(bank.dynamics[s][f]!=lastDynamics[s][f])put(mpcns::dynamicHostIndex(s,f),bank.dynamics[s][f]);
    for(std::size_t f=0;f<mpcns::extraFieldCount;++f)if(bank.extras[s][f]!=lastExtras[s][f])put(mpcns::extraHostIndex(s,f),bank.extras[s][f]);
    for(int f=0;f<mpcns::SlotCount;++f)if(bank.extras2[s][f]!=lastExtras2[s][f])put(mpcns::slotHostIndex(s,mpcns::SlotIndex(f)),bank.extras2[s][f]);
   }
   last=bank.bands;lastDynamics=bank.dynamics;lastExtras=bank.extras;lastExtras2=bank.extras2;reassert=true;
   for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)lastPages[f]=bank.dynamics[0][f];
   if(focus)put(selectionIndex,float(target)/float(slots-1));
   curveDirty=true;refreshProxies();displayUpdatePending=true;
   return true;
  };
  const auto currentBank=[&]{mpcns::HostBank bank;bank.bands=last;bank.dynamics=lastDynamics;bank.extras=lastExtras;bank.extras2=lastExtras2;return bank;};
  // One rising-edge dispatcher; returns after at most one action per tick.
  const auto runActions=[&]{
   const auto rising=[&](int a){return getNormalised(actionIndex(a))>=.5f&&actionLast[a]<.5f;};
   const auto done=[&](int a,bool ok){(void)ok;setFlag(a,false);};
   if(rising(mpcns::ActUndo)){const bool ok=manager_->undoLivePadded();if(ok)publish();done(mpcns::ActUndo,ok);return;}
   if(rising(mpcns::ActRedo)){const bool ok=manager_->redoLivePadded();if(ok)publish();done(mpcns::ActRedo,ok);return;}
   if(rising(mpcns::ActAbCopy)){manager_->saveAB(1-abSlot);done(mpcns::ActAbCopy,true);return;}
   const float abValue=getNormalised(actionIndex(mpcns::ActAbSlot));
   if(unsigned(std::lround(abValue))!=abSlot){
    // Switching A/B keeps the state being left in its slot; a slot that was never stored takes over the current state.
    const unsigned to=unsigned(std::lround(abValue));
    manager_->saveAB(abSlot);
    if(manager_->hasAB(to)){if(manager_->recallLivePaddedAB(to))publish();else{setNormalised(actionIndex(mpcns::ActAbSlot),float(abSlot));notifyHostParameterChanged(actionIndex(mpcns::ActAbSlot));return;}}
    else{manager_->saveAB(to);invalidateBank();}
    abSlot=to;actionLast[mpcns::ActAbSlot]=abValue;
   }
   const auto slot=selectedSlot();
   const auto bankAction=[&](int a,auto&& edit){
    if(!rising(a))return false;
    auto bank=currentBank();const auto target=edit(bank);
    if(target)commitBank(bank,*target==slots?slot:*target,false,*target!=slots);
    done(a,true);return true;
   };
   if(bankAction(mpcns::ActBandAdd,[&](mpcns::HostBank& b)->std::optional<std::size_t>{return mpcns::hostAddBand(b,currentFs());}))return;
   if(bankAction(mpcns::ActBandDelete,[&](mpcns::HostBank& b)->std::optional<std::size_t>{return mpcns::hostEraseBand(b,slot)?std::optional<std::size_t>{slots}:std::nullopt;}))return;
   if(bankAction(mpcns::ActBandDuplicate,[&](mpcns::HostBank& b){return mpcns::hostDuplicateBand(b,slot);}))return;
   if(bankAction(mpcns::ActBandSplit,[&](mpcns::HostBank& b){return mpcns::hostSplitBand(b,slot,getNormalised(actionIndex(mpcns::ActSplitMode))>=.5f,currentFs());}))return;
   const bool mono=getNormalised(actionIndex(mpcns::ActMono))>=.5f;
   if(mono!=lastMono){
    auto next=manager_->state();
    if(synthyboy::mpc::PageBinding::editConfig(next,"StereoWidth","mono",mono?1.:0.)&&manager_->commitLivePadded(next))publish(false);
    else setFlag(mpcns::ActMono,lastMono);
    lastMono=getNormalised(actionIndex(mpcns::ActMono))>=.5f;
    actionLast[mpcns::ActMono]=lastMono?1.f:0.f;
   }
   // An in-place live transaction can retain the old monitor. Keep its
   // last accepted slot until the replacement or disable command is queued.
   const bool solo=getNormalised(actionIndex(mpcns::ActSolo))>=.5f;
   const bool listen=getNormalised(mpcns::advIndex(mpcns::SidechainListen))>=.5f;
   if(reassert){
    reassertSolo=solo;
    reassertListen=listen;
    reassert=false;
   }
   if(solo&&(reassertSolo||soloSlot!=slot)){
    if(synthyboy::mpc::EQActions::solo(*manager_,slot,true)){soloSlot=slot;reassertSolo=false;}
    else if(!(manager_->state().bands[slot]&&manager_->state().bands[slot]->enabled))setFlag(mpcns::ActSolo,false);
   }else if(!solo){
    reassertSolo=false;
    if(soloSlot!=slots&&synthyboy::mpc::EQActions::solo(*manager_,slot,false))soloSlot=slots;
   }
   actionLast[mpcns::ActSolo]=getNormalised(actionIndex(mpcns::ActSolo));
   if(listen&&(reassertListen||listenSlot!=slot)){
    if(manager_->listenSidechain(slot)){listenSlot=slot;reassertListen=false;}
   }else if(!listen){
    reassertListen=false;
    if(listenSlot!=slots&&manager_->listenSidechain(std::nullopt))listenSlot=slots;
   }
   // Measured auto gain: the flag starts a capture, clearing it stops the capture and applies the measured compensation.
   const int captureIndex=mpcns::advIndex(mpcns::OutAutoGainCapture);
   const bool capture=getNormalised(captureIndex)>=.5f;
   if(capture&&!capturing){
    const auto adv=readAdv();
    if(measure_&&mpcns::advFlag(adv,mpcns::OutAutoGain)&&mpcns::advChoice(adv,mpcns::OutAutoGainMode)==1){measure_->start();capturing=true;}
    else put(captureIndex,0.f);
   }else if(!capture&&capturing){
    measure_->stop();capturing=false;
    if(const auto compensation=measure_->compensationDb()){
     const auto& s=manager_->state();
     measuredDb=*compensation+s.output.outputGainDb+s.output.autoGainDb;
     auto next=s;
     if(mpcns::applyAutoGain(next,lastAdv,currentFs(),measuredDb)&&manager_->commitLivePadded(next)){advDisplayDirty=true;curveDirty=true;}
    }
   }
  };
  const auto zoomIndex=[&]{return std::clamp(int(std::lround(double(getNormalised(mpcv::viewIndex(mpcv::ViewZoom)))*6)),0,6);};
  const auto runViewActions=[&]{
   const auto pulse=[&](mpcv::ViewParam a){const int i=mpcv::viewIndex(a);if(getNormalised(i)<.5f)return false;put(i,0.f);return true;};
   if(pulse(mpcv::ActZoomIn))put(mpcv::viewIndex(mpcv::ViewZoom),float(std::min(6,zoomIndex()+1))/6.f);
   if(pulse(mpcv::ActZoomOut)){const int z=std::max(0,zoomIndex()-1);put(mpcv::viewIndex(mpcv::ViewZoom),float(z)/6.f);if(z==0)put(mpcv::viewIndex(mpcv::ViewPan),.5f);}
   if(pulse(mpcv::ActChipPrev))put(mpcv::viewIndex(mpcv::ChipPage),0.f);
   if(pulse(mpcv::ActChipNext))put(mpcv::viewIndex(mpcv::ChipPage),1.f);
   const auto slot=selectedSlot();
   if(slot!=lastSelected){
    lastSelected=slot;
    put(mpcv::viewIndex(mpcv::ChipPage),float(mpcv::chipPageFor(int(slot),getNormalised(mpcv::viewIndex(mpcv::ChipPage))>=.5f?1:0)));
    // A native chip write refreshes the alias values in the SDK immediately.
    // Ask the host to reread the selected controls from the control thread.
    displayUpdatePending=true;
   }
   selection.reconcile(manager_->state().bands);
   const bool multi=isMulti();
   if(multi!=lastMulti){lastMulti=multi;selection.clear();if(multi)selection.select(manager_->state().bands,slot);}
   selMask=multi?std::uint32_t(selection.bits().to_ulong()):(1u<<slot);
  };
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
  // Several selected bands move together (frequency ratio, gain delta; with piano snap each band snaps to its own note; Dynamic page: threshold delta).
  const auto groupMove=[&](const synthyboy::mpc::GraphEdit& edit,auto& encoded,auto& dynamic){
   using Reg=synthyboy::plugin::ParameterRegistry;
   constexpr auto fi=std::size_t(Field::Frequency);
   const auto f0=Reg::fromNormalized(Field::Frequency,last[edit.slot][fi],currentFs());
   for(std::size_t t=0;t<slots;++t){
    if(t==edit.slot||!selection.contains(t))continue;
    auto e=edit;e.slot=t;
    if(edit.action==synthyboy::mpc::GraphAction::MoveTo){
     const auto fk=Reg::fromNormalized(Field::Frequency,last[t][fi],currentFs());
     if(!f0||!fk||*f0<=0)continue;
     const double target=*fk*(edit.a/ *f0);
     const auto note=synthyboy::mpc::snapToScale(target,readView(0).scaleMask);
     e.a=note?*note:target;
    }
    const auto& state=manager_->state();
    const auto& applied=state.bands[t];
    (void)synthyboy::mpc::stageGraphEdit(e,currentFs(),encoded,dynamic,nullptr,applied?&*applied:nullptr,state.staticGainScale);
   }
  };
  // Fit the stroke's captured frequency/gain points off the audio thread and replace the bank as one undoable transaction.
  mpcns::GraphStroke pendingStroke{};
  const auto applySketch=[&](const synthyboy::mpc::GraphEdit& edit){
   const auto sketchIndex=mpcv::viewIndex(mpcv::ViewSketch);
   if(getNormalised(sketchIndex)<.5f)return;
   put(sketchIndex,0.f);   // one stroke per activation
   const auto count=std::size_t(std::clamp(edit.a,0.,128.));
   const auto& state=manager_->state();
   if(count<2)return;
   try{
    synthyboy::mpc::Sketch sketch;
    for(std::size_t i=0;i<count;++i)sketch.appendPoint(pendingStroke[i].first,pendingStroke[i].second);
    const auto fit=sketch.fit(currentFs(),8,cancelFit);
    if(!fit||cancelFit()||edit.generation!=overlay_->graphEdits.generation())return;
    if(const auto bank=mpcns::hostSketchBank(state,fit->bands,currentFs()))commitBank(*bank,0,true);
   }catch(...){SBEQ_LOG(Error,"exception caught in sketch fit/commit");}
  };
#endif
  std::uint64_t lastDisplayRevision=0;
  synthyboy::plugin::EQTelemetry latestTelemetry{};
  auto nextDisplay=std::chrono::steady_clock::now();
  float lastMode=-1;
  unsigned lastMatchSignature=0;
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
  bool markerReported=false;
  std::optional<synthyboy::mpc::GraphEdit> pendingGraph;
  auto pendingGraphSince=std::chrono::steady_clock::now();
#endif
  while(!stop_.load(std::memory_order_acquire)){
   if(sbeqIter<3)SBEQ_HOOK_CHECK("worker loop");
   SBEQ_FIRST(sbeqIter,3,Info,"control worker loop iteration %d",sbeqIter);SBEQ_STACK("control worker run loop");SBEQ_TICK();
   if(resetPhase_.load(std::memory_order_acquire)==ResetPhase::Requested){
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
    pendingGraph.reset();
#endif
    invalidateBank();
    advDisplayDirty=true;
    if(swapInFlight&&swap_.pending()&&swap_.withdraw()){next_.reset();swapInFlight=false;}
    resetPhase_.store(ResetPhase::Quiescent,std::memory_order_release);
    while(resetPhase_.load(std::memory_order_acquire)==ResetPhase::Quiescent&&!stop_.load(std::memory_order_acquire)){
     SBEQ_TICK();   // the audio-thread ring keeps draining while the worker is parked
     std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if(stop_.load(std::memory_order_acquire))return;   // the host thread is joining us: no host callback and no touch of shared state after stop
    if(swapInFlight&&swap_.takeRetired()){
     manager_=std::move(next_);swapInFlight=false;rejected.reset();
     if(!stop_.load(std::memory_order_acquire))reportLatency(int(manager_->latency()));
     manager_->saveAB(abSlot);
    }
    resetMatchActions();
    analyzer_.reset();analyzer_.resetMatch();synthyboy::mpc::resetInPlace(analyzer_.displayTelemetry());synthyboy::mpc::resetInPlace(latestTelemetry);curveDirty=true;
    publishAnalyzer();
    rebaseActions();abSlot=unsigned(std::lround(getNormalised(actionIndex(mpcns::ActAbSlot))));lastMono=getNormalised(actionIndex(mpcns::ActMono))>=.5f;soloSlot=listenSlot=slots;reassert=reassertSolo=reassertListen=false;
    if(capturing){measure_->stop();capturing=false;}
    put(mpcns::advIndex(mpcns::OutAutoGainCapture),0.f);put(mpcns::advIndex(mpcns::SidechainListen),0.f);   // transient: never restored from a project
    for(const auto a:{synthyboy::mpc::ActZoomIn,synthyboy::mpc::ActZoomOut,synthyboy::mpc::ActChipPrev,synthyboy::mpc::ActChipNext,synthyboy::mpc::ViewSketch,synthyboy::mpc::ViewList})put(synthyboy::mpc::viewIndex(a),0.f);
    replay=true;
    continue;
   }
   // Structural swap (latency change): audio takes the offered manager only while the transport is stopped. If the transport started
   // again first, the offer is withdrawn and tried again at the next stop; once audio has switched, the old manager is released here.
   if(swapInFlight){
    if(swap_.pending()&&!stopped_.load(std::memory_order_acquire)&&swap_.withdraw()){next_.reset();swapInFlight=false;}
    else if(swap_.takeRetired()){
     manager_=std::move(next_);swapInFlight=false;rejected.reset();
     if(!stop_.load(std::memory_order_acquire))reportLatency(int(manager_->latency()));
     manager_->saveAB(abSlot);   // history and the other A/B slot start over with the new engine
     reassert=true;curveDirty=true;advDisplayDirty=true;displayUpdatePending=true;
     replay=false;
    }
   }
   if(listWatch_.shouldClose([&](int i){return getNormalised(i);}))put(mpcv::viewIndex(mpcv::ViewList),0.f);
   if(replay){
    if(manager_->replayPaddedState())replay=false;
   }else if(!swapInFlight){
    hostControls.update(controlChanges_,readParameter);
    const auto& requested=hostControls.snapshot();
    const auto& pages=requested.pages;
    const auto& dynamics=requested.dynamics;
    const auto& limiter=requested.limiter;
    const auto& extras=requested.extras;
    const auto& extras2=requested.extras2;
    const auto& adv=requested.adv;
    const auto request=mpcns::structuralFrom(adv);
    // Keep retrying a rejected live commit even if there is no new SDK write.
    if(requested.bands!=last||pages!=lastPages||dynamics!=lastDynamics||limiter!=lastLimiter||extras!=lastExtras||extras2!=lastExtras2||mpcns::advLiveDiffers(adv,lastAdv)){
     auto values=requested.bands;
     // Link L+R: an edit of one half of a split pair is copied to the other half (host values, so the skin shows both).
     if(getNormalised(mpcns::advIndex(mpcns::StereoLink))>=.5f){
      const auto edited=values;
      if(mpcns::mirrorLinked(values,last))
       for(std::size_t s=0;s<slots;++s)for(int f=0;f<fields;++f)if(values[s][f]!=edited[s][f])put(mpcns::bandHostIndex(s,f),values[s][f]);
     }
     auto next=manager_->state();
     if(applyValues(next,values,&last)&&synthyboy::mpc::applyPageHost(next,pages,&lastPages)&&applyDynamicAll(next,dynamics,extras,extras2)&&synthyboy::mpc::applyLimiterHost(next,limiter)&&
        mpcns::applyAdvLive(next,adv)&&mpcns::applyAutoGain(next,adv,currentFs(),measuredDb)&&manager_->commitLivePadded(next)){
      last=values;lastPages=pages;lastDynamics=dynamics;lastLimiter=limiter;lastExtras=extras;lastExtras2=extras2;lastAdv=adv;curveDirty=true;reassert=true;advDisplayDirty=true;
     }
    }
    // Structural settings (FIR taps, spectral FFT, character, oversampling): a rebuilt manager with the new latency budget is handed over
    // while the transport is stopped. The request stays in the host parameters until then (adv_state shows Pending).
    if(!swapInFlight&&stopped_.load(std::memory_order_acquire)&&request!=mpcns::structuralOf(manager_->state().advanced)&&!(rejected&&*rejected==request)&&hostSettled()){
     auto candidate=manager_->snapshot();
     mpcns::applyStructural(candidate.advanced,request);
     const double curFs=currentFs();
     bool ok=applyDynamicAll(candidate,lastDynamics,lastExtras,lastExtras2)&&mpcns::applyAdvLive(candidate,lastAdv)&&mpcns::applyAutoGain(candidate,lastAdv,curFs,measuredDb);
     if(ok)try{
      auto built=std::make_unique<Manager>(curFs,candidate,mpcns::latencyBudget(curFs,candidate.advanced));
      built->configureAnalyzerStopped(analyzer_.configure(curFs));
      next_=std::move(built);
      if(swap_.offer(next_.get()))swapInFlight=true;else{next_.reset();ok=false;}
     }catch(...){ok=false;SBEQ_LOG(Error,"exception caught while building the structural replacement manager");}
     if(!ok){rejected=request;advDisplayDirty=true;}
    }
   }
   // Do not publish edits against the manager being retired.
   const bool canEdit=!replay&&!swapInFlight;
   if(canEdit){if(advDisplayDirty){refreshAdvDisplay();advDisplayDirty=false;}runActions();runViewActions();publishBandControlWrites();}
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   if(overlay_&&canEdit){
    auto& queue=overlay_->graphEdits;
    synthyboy::mpc::GraphEdit edit;
    // Keep an unaccepted edit until the DSP queue has space; don't discard
    // motion increments or block the overlay/audio threads.
    if(!pendingGraph)for(unsigned i=0;i<128&&queue.pop(edit,&pendingStroke);++i){
     if(edit.generation!=queue.generation())continue;
     if(edit.action==synthyboy::mpc::GraphAction::Pan){
      const double zoom=synthyboy::mpc::viewZooms[zoomIndex()];
      if(zoom>1)put(mpcv::viewIndex(mpcv::ViewPan),float(std::clamp(double(getNormalised(mpcv::viewIndex(mpcv::ViewPan)))+edit.a/(zoom-1),0.,1.)));
      continue;
     }
     if(edit.action==synthyboy::mpc::GraphAction::ToggleSelect){
      // Multi-select membership: the band is followed by its persistent id; the focused band (selected_band) follows the selection.
      if(const auto target=synthyboy::mpc::resolveGraphEdit(edit,manager_->state().bands)){
       selection.toggle(manager_->state().bands,target->slot);
       if(const auto primary=selection.primary())put(selectionIndex,float(*primary)/float(slots-1));
       refreshProxies();
      }
      continue;
     }
     pendingGraph=edit;pendingGraphSince=std::chrono::steady_clock::now();break;
    }
    if(pendingGraph){
     if(pendingGraph->generation!=queue.generation())pendingGraph.reset();
     else if(std::chrono::steady_clock::now()-pendingGraphSince>std::chrono::milliseconds(500)){
      // An unavailable DSP/host must not replay old touch motion after resuming.
      queue.invalidate();pendingGraph.reset();
     }
     else if(pendingGraph->action==synthyboy::mpc::GraphAction::SketchApply){
      if(hostSettled()){applySketch(*pendingGraph);pendingGraph.reset();}
     }
     else if(hostSettled()){
      auto staged=currentBank();auto& encoded=staged.bands;auto& dynamic=staged.dynamics;
      // The edit follows its band by the persistent id; a band that is gone drops the edit.
      const auto& state=manager_->state();
      const auto target=synthyboy::mpc::resolveGraphEdit(*pendingGraph,state.bands);
      if(target)pendingGraph=target;
      const auto* applied=target&&target->action!=mpcns::GraphAction::Add?&*state.bands[target->slot]:nullptr;
      const auto slot=target?mpcns::stageGraphEdit(*pendingGraph,currentFs(),encoded,dynamic,&staged,applied,state.staticGainScale):std::optional<std::size_t>{};
      if(!slot)pendingGraph.reset();
      else{
       if((pendingGraph->action==synthyboy::mpc::GraphAction::Move||pendingGraph->action==synthyboy::mpc::GraphAction::MoveTo||pendingGraph->action==synthyboy::mpc::GraphAction::MoveThreshold)&&isMulti()&&selection.contains(pendingGraph->slot)&&selection.bits().count()>1)
        groupMove(*pendingGraph,encoded,dynamic);
       auto next=manager_->state();
       // The extras (slope, detector ...) belong to the band: a moved band takes them along, a reset or new band starts from the factory.
       auto& extras=staged.extras;auto& extras2=staged.extras2;
       if(pendingGraph->action==synthyboy::mpc::GraphAction::MoveSlot){std::swap(extras[pendingGraph->slot],extras[*slot]);std::swap(extras2[pendingGraph->slot],extras2[*slot]);}
       else if(pendingGraph->action==synthyboy::mpc::GraphAction::Add||pendingGraph->action==synthyboy::mpc::GraphAction::Reset){extras[*slot]=synthyboy::mpc::factoryExtras();extras2[*slot]=synthyboy::mpc::factoryExtras2();}
       if((pendingGraph->action==mpcns::GraphAction::Add||pendingGraph->action==mpcns::GraphAction::Reset)&&next.bands[*slot])next.bands[*slot]->id=0;
       const bool changed=mpcns::graphIdentityChange(pendingGraph->action)||encoded!=last||dynamic!=lastDynamics||extras!=lastExtras||extras2!=lastExtras2;
       const auto commitGraph=[&]{
        if(!applyValues(next,encoded,&last)||!applyDynamicAll(next,dynamic,extras,extras2)||!mpcns::applyAutoGain(next,lastAdv,currentFs(),measuredDb))return false;
        mpcns::carryMovedIds(next.bands,manager_->state().bands,*pendingGraph,*slot);
        return hostSettled()&&pendingGraph->generation==queue.generation()&&manager_->commitLivePadded(next,pendingGraph->historyGroup);
       };
       if(!changed||commitGraph()){
        // Stable parameter IDs and selected aliases share the same SDK path
        // as native controls. Recheck each field just before publication to
        // preserve concurrent host writes that are already visible.
        const auto publishGraphValue=[&](int index,float previous,float value){
         if(previous!=value&&getNormalised(index)==previous){setNormalised(index,value);notifyHostParameterChanged(index);}
        };
        for(std::size_t s=0;s<slots;++s){
         for(int f=0;f<fields;++f)publishGraphValue(mpcns::bandHostIndex(s,f),last[s][f],encoded[s][f]);
         for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)publishGraphValue(mpcns::dynamicHostIndex(s,f),lastDynamics[s][f],dynamic[s][f]);
         for(std::size_t f=0;f<mpcns::extraFieldCount;++f)publishGraphValue(mpcns::extraHostIndex(s,f),lastExtras[s][f],extras[s][f]);
         for(int f=0;f<mpcns::SlotCount;++f)publishGraphValue(mpcns::slotHostIndex(s,mpcns::SlotIndex(f)),lastExtras2[s][f],extras2[s][f]);
        }
        if(changed){
         last=encoded;lastDynamics=dynamic;lastExtras=extras;lastExtras2=extras2;reassert=true;
         for(std::size_t f=0;f<synthyboy::mpc::dynamicFieldCount;++f)lastPages[f]=dynamic[0][f];
         curveDirty=true;
        }
        if(pendingGraph->action==synthyboy::mpc::GraphAction::Add&&isMulti())selection.select(manager_->state().bands,*slot);
        if(pendingGraph->action==synthyboy::mpc::GraphAction::Select||pendingGraph->action==synthyboy::mpc::GraphAction::Add||pendingGraph->action==synthyboy::mpc::GraphAction::MoveSlot){
         const float selection=float(*slot)/float(slots-1);
         if(getNormalised(selectionIndex)!=selection){setNormalised(selectionIndex,selection);notifyHostParameterChanged(selectionIndex);}
        }
        refreshProxies();displayUpdatePending=true;pendingGraph.reset();
       }
      }
     }
    }
   }
#endif
   const auto before=analyzer_.frame();
   const auto wasReady=analyzer_.ready();
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   const float marker=synthyboy_mpc::overlay::instanceParamValue(overlaySlot_);
   if(!markerReported||getNormalised(overlayIndex)!=marker){setNormalised(overlayIndex,marker);notifyHostParameterChanged(overlayIndex);markerReported=true;}
#endif
   const bool settingsChanged=analyzer_.settings(readAnalyzerSettings());
   auto& match=analyzer_.match();
   const auto flag=[&](int i){return getNormalised(matchBase+i)>=.5f;};
   // Capture flags are held by the gesture. Commands are one-shot and
   // acknowledged even when a missing capture makes the command invalid.
   const unsigned pulses=matchPulses_.exchange(0,std::memory_order_acq_rel);
   const bool clear=pulses&(1u<<7),generate=pulses&(1u<<2),apply=pulses&(1u<<6);
   for(int i:{2,6,7})if(pulses&(1u<<i))put(matchBase+i,0.f);
   if(clear){analyzer_.resetMatch();put(matchBase,0.f);put(matchBase+1,0.f);}
   analyzer_.matchCapture(flag(0),flag(1),std::clamp(int(std::lround(getNormalised(matchBase+5)*2)),0,2));
   analyzer_.drain(*manager_,16);
   const auto cancelMatch=[&]{return cancelFit()||(matchPulses_.load(std::memory_order_acquire)&(1u<<7));};
   if(generate&&!clear)match.generate(1+unsigned(std::lround(getNormalised(matchBase+3)*23)),getNormalised(matchBase+4),getNormalised(matchBase+8),cancelMatch);
   if(apply&&!clear&&!canEdit)matchPulses_.fetch_or(1u<<6,std::memory_order_release);
   if(apply&&!clear&&canEdit&&!cancelMatch()){
    const auto hostBefore=readHost();
    auto next=manager_->state();
    if(hostBefore==last&&match.stage(next)){
     auto encoded=last;bool ok=true;
     for(std::size_t slot=0;slot<slots;++slot)if(next.bands[slot]){
      for(int f=0;f<fields;++f){auto n=Binding::read(*next.bands[slot],synthyboy::plugin::bandFields[f].field,currentFs());if(!n){ok=false;break;}encoded[slot][f]=static_cast<float>(*n);}
     }
     if(ok&&hostSettled()&&applyDynamicAll(next,lastDynamics,lastExtras,lastExtras2)&&synthyboy::mpc::applyAutoGain(next,lastAdv,currentFs(),measuredDb)&&!cancelMatch()&&manager_->commitLivePadded(next)){
      for(std::size_t slot=0;slot<slots;++slot)for(int f=0;f<fields;++f)if(encoded[slot][f]!=last[slot][f]){
       const int index=synthyboy::mpc::bandHostIndex(slot,f);setNormalised(index,encoded[slot][f]);notifyHostParameterChanged(index);
      }
      invalidateBank();
    advDisplayDirty=true;last=encoded;refreshProxies();match.applied(true);curveDirty=true;
     }else match.applied(false);
    }else if(hostBefore!=last)match.applied(false);
   }
   unsigned matchSignature=unsigned(match.status())+unsigned(match.sourceFrames())*31u+unsigned(match.referenceFrames())*997u;
   auto& display=analyzer_.displayTelemetry();
   synthyboy::plugin::EQTelemetry telemetry{};
   bool received=false;
   for(unsigned i=0;i<32&&manager_->pollTelemetry(telemetry);++i){latestTelemetry=telemetry;received=true;}
   // Graph view: a changed zoom window needs resampled curves; the other settings are carried in the frame as they are.
   const auto viewNow=readView(selMask);
   if(!(display.view==viewNow)){
    if(display.view.zoom!=viewNow.zoom||display.view.pan!=viewNow.pan)curveDirty=true;
    display.view=viewNow;++display.revision;
   }
   const auto slot=selectedSlot();
   if(received||display.dynamicSlot!=slot||curveDirty)display.read(latestTelemetry,manager_->state(),slot);
   const auto now=std::chrono::steady_clock::now();
   // Sample only at display cadence, not at audio/control polling frequency.
   const auto& dynamicBank=manager_->state().dynamics;
   const bool dynamicActive=std::any_of(dynamicBank.begin(),dynamicBank.end(),[](const auto& d){return d&&d->enabled;});
   if(curveDirty||(dynamicActive&&received&&now>=nextDisplay)){
    display.sampleEQ(manager_->state(),currentFs(),&latestTelemetry,&viewNow);curveDirty=false;
   }
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   const auto graphGeneration=overlay_->graphEdits.generation();
   if(display.graphGeneration!=graphGeneration){display.graphGeneration=graphGeneration;++display.revision;}
#endif
   const bool displayChanged=display.revision!=lastDisplayRevision&&now>=nextDisplay;
   if(displayChanged){lastDisplayRevision=display.revision;nextDisplay=now+std::chrono::milliseconds(33);}
   const bool matchChanged=matchSignature!=lastMatchSignature;lastMatchSignature=matchSignature;
   const float mode=getNormalised(analyzerModeIndex);
   if(before!=analyzer_.frame()||wasReady!=analyzer_.ready()||mode!=lastMode||settingsChanged||matchChanged||displayChanged){publishAnalyzer();lastMode=mode;}
   if(displayUpdatePending&&!stop_.load(std::memory_order_acquire)){displayUpdatePending=false;requestDisplayUpdate();}
   std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
 }
public:
 static mpc::Param toParam(const synthyboy::mpc::HostParam& h){
  using K=synthyboy::mpc::HostParam::Kind;
  mpc::Param out;
  switch(h.kind){
   case K::Int:out=mpc::intParam(h.id.c_str(),h.label.c_str(),int(h.min),int(h.max),int(h.def));break;
   case K::Bool:out=mpc::boolParam(h.id.c_str(),h.label.c_str(),h.def>=.5f);break;
   case K::Choice:out=mpc::choiceParam(h.id.c_str(),h.label.c_str(),h.choices,int(h.def));break;
   case K::Float:
    if(h.curve==(char)103)out=mpc::logParam(h.id.c_str(),h.label.c_str(),h.min,h.max,h.def,h.unit.c_str(),h.decimals);
    else out=mpc::floatParam(h.id.c_str(),h.label.c_str(),h.min,h.max,h.def,h.unit.c_str(),h.decimals,h.curve==(char)115?.4f:1.f);
    break;
  }
  out.automatable=synthyboy::mpc::hostParamAutomatable(h.id);
  return out;
 }
 SynthyBoyEQ():mpc::Plugin(makeInfo()){
  // Every host parameter comes from the one ordered table in HostParams.h (host index = position); the table is built once here and never again.
  {
   const auto table=synthyboy::mpc::hostParams();
   for(const auto& h:table)addParam(toParam(h));
#if SYNTHYBOYEQ_DEV_LOG
   std::uint64_t hash=1469598103934665603ull;   // FNV-1a over the ordered parameter ids: a changed table (host ABI) shows as another hash
   for(const auto& h:table){for(const char c:h.id){hash^=std::uint8_t(c);hash*=1099511628211ull;}hash^=0xff;hash*=1099511628211ull;}
   SBEQ_LOG(Info,"plugin constructed this=%p params=%zu table_hash=%016llx initial_latency=%d",static_cast<const void*>(this),table.size(),(unsigned long long)hash,info().latencySamples);
#endif
  }
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
  overlaySlot_=synthyboy::mpc::attachAnalyzer(*overlay_);
  if(overlaySlot_<0)SBEQ_LOG(Error,"overlay attach returned %d (negative = no free overlay plane, unverified against the kit)",overlaySlot_);else SBEQ_LOG(Info,"overlay attached slot=%d",overlaySlot_);
  setNormalised(overlayIndex,synthyboy_mpc::overlay::instanceParamValue(overlaySlot_));
#endif
  rebuildThread_=std::thread([this]{rebuildLoop();});
 }
 // Normalized band and dynamic proxies show the physical value (HostValueText.h); everything else keeps the SDK text.
 bool formatValue(int index,float plainValue,std::string& out) override {
  if(index<0||index>=numParams()){SBEQ_COUNT(FormatFailures);SBEQ_RT("formatValue unexpected index",index,0);return false;}   // no table is built per call
  const double fs=currentFs();
  return synthyboy::mpc::hostValueText(index,plainValue,fs>0?fs:48000.,out);
 }
 void parameterChanged(int index,float) override {
  SBEQ_COUNT(ParamChanges);
  controlChanges_.mark(index);
  if(index>=matchBase&&index<matchBase+9){
   const unsigned pulse=matchPulseMask&(1u<<(index-matchBase));
   if(pulse){
    if(getNormalised(index)>=.5f)matchPulses_.fetch_or(pulse,std::memory_order_release);
    return;
   }
   // The reference input is a choice. Its writes must reach the list watcher.
  }
  if(index==synthyboy::mpc::viewIndex(synthyboy::mpc::ViewList)){
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   overlay_->choiceListChanged(getNormalised(index));
#else
   listWatch_.flagChanged(getNormalised(index));
#endif
   return;
  }
  if(refreshing_==this)return;
  listWatch_.targetWritten(index);
  if(index==selectionIndex){refreshProxies();return;}
  if(index>=proxyBase&&index<proxyBase+fields){
   writeBandControlFromProxy(index-proxyBase,index);
  }else if(index>=synthyboy::mpc::dynamicProxyBase&&index<synthyboy::mpc::dynamicProxyBase+int(synthyboy::mpc::dynamicFieldCount)){
   setNormalised(synthyboy::mpc::dynamicHostIndex(selectedSlot(),index-synthyboy::mpc::dynamicProxyBase),getNormalised(index));
  }else if(index>=synthyboy::mpc::extraProxyBase&&index<synthyboy::mpc::extraProxyBase+int(synthyboy::mpc::extraFieldCount)){
   setNormalised(synthyboy::mpc::extraHostIndex(selectedSlot(),std::size_t(index-synthyboy::mpc::extraProxyBase)),getNormalised(index));
  }else if(index==synthyboy::mpc::slotProxyIndex(synthyboy::mpc::FlatTiltSlope)){
   writeBandControlFromProxy(fields,index);
  }else if(index>=synthyboy::mpc::advProxyBase&&index<synthyboy::mpc::advProxyBase+synthyboy::mpc::legacySlotCount){
   setNormalised(synthyboy::mpc::slotHostIndex(selectedSlot(),synthyboy::mpc::SlotIndex(index-synthyboy::mpc::advProxyBase)),getNormalised(index));
  }else{
   const auto slot=selectedSlot();
   const int slotStart=synthyboy::mpc::slotHostIndex(slot,synthyboy::mpc::SlotIndex(0));
   if((index>=slotStart&&index<slotStart+synthyboy::mpc::legacySlotCount)||
      index==synthyboy::mpc::slotHostIndex(slot,synthyboy::mpc::FlatTiltSlope)){refreshProxies();return;}
   const int extraStart=synthyboy::mpc::extraHostIndex(slot,0);
   if(index>=extraStart&&index<extraStart+int(synthyboy::mpc::extraFieldCount)){refreshProxies();return;}
   const int dynamicStart=synthyboy::mpc::dynamicHostIndex(slot,0);
   const int bandStart=synthyboy::mpc::bandHostIndex(slot,0);
   if((index>=bandStart&&index<bandStart+fields)||
      (index>=dynamicStart&&index<dynamicStart+int(synthyboy::mpc::dynamicFieldCount)))refreshProxies();
  }
 }
 ~SynthyBoyEQ()override{
  SBEQ_LOG(Info,"plugin destroyed this=%p",static_cast<const void*>(this));
  (void)gate_.begin();
  rebuildStop_.store(true,std::memory_order_release);
  joinRebuild();
  stopWorker();
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
  if(overlay_&&!synthyboy::mpc::detachAnalyzer(*overlay_)) (void)overlay_.release();
#endif
 }
 void joinRebuild()noexcept{if(rebuildThread_.joinable())rebuildThread_.join();}
 // The SDK clears prepared_ on every effSetSampleRate / effSetBlockSize and prepares in effMainsChanged, or lazily inside processReplacing
 // (framework/mpc_plugin.h internalProcess). Rules: nothing is rebuilt when rate and block are unchanged; a prepare that reaches us from the audio thread only
 // records the request, holds process() in silence and lets a pre-spawned helper thread do the rebuild; a rebuild never frees what a running process() reads (ProcessGate).
 void prepare(double sr,int block)override{
  const bool audio=onAudioThread();
  SBEQ_LOG(Info,"prepare sr=%.1f block=%d on_audio_thread=%d on_load_thread=%d (load thread %s)",sr,block,audio?1:0,SBEQ_IS_LOAD_THREAD()?1:0,SBEQ_LOAD_THREAD_TAG());
  const auto builtBlock=builtBlock_.load(std::memory_order_acquire);
  if(synthyboy::mpc::prepareUnchanged(builtBlock!=0,sr,builtSr_.load(std::memory_order_acquire),block,builtBlock)){SBEQ_LOG(Info,"prepare: unchanged sr and block, nothing to rebuild");return;}
  if(audio){
   // Audio thread: no join, no thread creation, no lock, no allocation, no host callback here.
   SBEQ_RT("prepare on the audio thread: rebuild deferred, silence until done",int(sr),block);
   pendingSr_.store(sr,std::memory_order_release);pendingBlock_.store(block,std::memory_order_release);
   gate_.hold();
   rebuildRequested_.store(true,std::memory_order_release);
   return;
  }
  std::lock_guard<std::mutex> lock(prepareMutex_);
  doPrepare(sr,block);
 }
 void rebuildLoop(){
  dropRealtimePolicy();SBEQ_THREAD_INIT();SBEQ_LOG(Info,"rebuild helper started");
  while(!rebuildStop_.load(std::memory_order_acquire)){
   if(!rebuildRequested_.exchange(false,std::memory_order_acq_rel)){
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    continue;
   }
   std::lock_guard<std::mutex> lock(prepareMutex_);
   const double sr=pendingSr_.load(std::memory_order_acquire);const int block=pendingBlock_.load(std::memory_order_acquire);
   try{
    const auto builtBlock=builtBlock_.load(std::memory_order_acquire);
    if(!synthyboy::mpc::prepareUnchanged(builtBlock!=0,sr,builtSr_.load(std::memory_order_acquire),block,builtBlock))doPrepare(sr,block);
   }catch(...){SBEQ_LOG(Error,"exception caught in the rebuild helper");}
   if(rebuildRequested_.load(std::memory_order_acquire))gate_.hold();
   else gate_.end();
  }
 }
 void doPrepare(double sr,int block){
  synthyboy::mpc::RebuildScope scope(gate_);   // process() outputs silence from here to the end; waits for a block in flight
  if(!scope.ok()){SBEQ_LOG(Error,"prepare: process() did not leave within 2 s, rebuild abandoned (nothing was freed)");return;}
  builtSr_.store(0,std::memory_order_release);builtBlock_.store(0,std::memory_order_release);
  SBEQ_LOG(Info,"prepare step: stopWorker");stopWorker();
  SBEQ_LOG(Info,"prepare step: swap uninstall");swap_.install(nullptr);
  SBEQ_LOG(Info,"prepare step: manager reset");manager_.reset();
  SBEQ_LOG(Info,"prepare step: next/measure reset");next_.reset();measure_.reset();
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
  SBEQ_LOG(Info,"prepare step: overlay graphEdits invalidate");
  if(overlay_)overlay_->graphEdits.invalidate();
#endif
  SBEQ_LOG(Info,"prepare step: analyzer reset");analyzer_.reset();
  SBEQ_LOG(Info,"prepare step: publishAnalyzer");publishAnalyzer();
  resetPhase_.store(ResetPhase::Idle);
  SBEQ_LOG(Info,"prepare step: teardown done, building");
  try{
   if(block<=0||!io_.prepare(static_cast<std::size_t>(block))){SBEQ_LOG(Error,"prepare rejected: block=%d (StereoAudioIO.prepare failed or block<=0)",block);return;}
   fs_.store(sr,std::memory_order_release);
   refreshProxies();
   const auto values=readHost();
   namespace mpcns=synthyboy::mpc;
   const auto pages=readPages();
   const auto dynamics=readDynamics();
   const auto extras=readExtras();
   const auto extras2=readExtras2();
   const auto limiter=readLimiter();
   const auto adv=readAdv();
   const double measuredDb=mpcns::advPlain(mpcns::OutAutoGainDb,adv[mpcns::OutAutoGainDb]);   // the measured value survives a project reload in its display parameter
   // The requested structural settings (phase mode, FIR taps, spectral FFT, character, oversampling) are applied here; a request the engine
   // cannot realise (for example linear phase with a Left / Right band) falls back to zero latency and shows as Rejected.
   const auto build=[&](const mpcns::Structural& request)->std::unique_ptr<Manager>{
    Config initial;
    if(!applyValues(initial,values)||!mpcns::applyPageHost(initial,pages)||!mpcns::applyDynamicHost(initial,dynamics))return {};
    mpcns::applyStructural(initial.advanced,request);
    if(!mpcns::applyExtraHost2(initial,extras,extras2)||!mpcns::applyLimiterHost(initial,limiter)||!mpcns::applyAdvLive(initial,adv)||!mpcns::applyAutoGain(initial,adv,sr,measuredDb))return {};
    try{return std::make_unique<Manager>(sr,initial,mpcns::latencyBudget(sr,initial.advanced));}catch(...){SBEQ_LOG(Error,"exception caught while constructing the Manager");return {};}
   };
   const auto request=mpcns::structuralFrom(adv);
   std::optional<mpcns::Structural> rejected;
   manager_=build(request);
   if(!manager_&&!(request==mpcns::Structural{})){rejected=request;manager_=build(mpcns::Structural{});SBEQ_LOG(Warn,"structural request rejected, fell back to zero latency");}
   if(!manager_){SBEQ_LOG(Error,"prepare: no manager could be built, plugin passes silence");return;}
   manager_->configureAnalyzerStopped(analyzer_.configure(sr));
   measure_=std::make_unique<mpcns::AutoGainMeasure>(sr);
   analyzer_.packetTap([this](const synthyboy::plugin::AnalyzerPacket& p){if(measure_)measure_->consume(p);});
   swap_.install(manager_.get());
   reportLatency(static_cast<int>(manager_->latency()));   // only when it differs from the value already announced (constructor), never from the audio thread (prepare defers)
   SBEQ_LOG(Info,"prepared latency=%d announced=%d",static_cast<int>(manager_->latency()),info().latencySamples);
   stop_.store(false,std::memory_order_release);worker_=std::thread([this,values,pages,dynamics,limiter,extras,extras2,adv,rejected,measuredDb]{run(values,pages,dynamics,limiter,extras,extras2,adv,rejected,measuredDb);});
   // Only publish success once worker construction has succeeded.
   builtSr_.store(sr,std::memory_order_release);builtBlock_.store(io_.capacity(),std::memory_order_release);
  }catch(...){SBEQ_LOG(Error,"exception caught in prepare");stopWorker();swap_.install(nullptr);manager_.reset();}
 }
 // Single overlay consumer; must stop before plugin destruction.
 bool takeAnalyzerFrame(synthyboy::mpc::AnalyzerFrame& out) noexcept {
  SBEQ_CALLBACK("takeAnalyzerFrame");
  SBEQ_ONCE_LOG(Info,"first takeAnalyzerFrame");
  return analyzerMailbox_.takeLatest(out);
 }
 void reset()override{
  // SDK can call reset from audio after chunk load. Never join/allocate here.
  auto idle=ResetPhase::Idle;
  resetPhase_.compare_exchange_strong(idle,ResetPhase::Requested,std::memory_order_acq_rel);
 }
 __attribute__((noinline))
 static bool renderAudioBlock(synthyboy::mpc::StereoAudioIO& io,Manager& manager,const mpc::ProcessContext& ctx)noexcept{
  return io.process(manager,ctx.inputs,ctx.numInputs,ctx.outputs,ctx.numOutputs,ctx.numFrames);
 }
 void process(mpc::ProcessContext& ctx)override{
  SBEQ_THREAD_INIT();SBEQ_STACK_RT("stack process entry");SBEQ_ONCE_RT("process: first call frames/inputs/outputs",ctx.numFrames,ctx.numInputs*1000+ctx.numOutputs);
  SBEQ_COUNT(ProcessCalls);
  audioThread_.store((std::uintptr_t)pthread_self(),std::memory_order_relaxed);
  const auto silence=[&]{
   if(ctx.outputs&&ctx.numFrames>0)for(int c=0;c<ctx.numOutputs;++c)
    if(ctx.outputs[c])std::fill_n(ctx.outputs[c],ctx.numFrames,0.f);
  };
  // A teardown / rebuild is pending or running (prepare): never touch the engine, answer silence for this block.
  if(!gate_.enter()){SBEQ_COUNT(ProcessFallbacks);SBEQ_ONCE_RT("process: silence while a rebuild is pending",ctx.numFrames,0);silence();return;}
  struct Leave{synthyboy::mpc::ProcessGate& g;~Leave(){g.leave();}} leave{gate_};
  const bool stopped=ctx.transport.valid&&!ctx.transport.playing;
  stopped_.store(stopped,std::memory_order_release);
  Manager* manager=swap_.acquire(stopped);
  if(manager&&resetPhase_.load(std::memory_order_acquire)==ResetPhase::Quiescent){
   manager->resetPaddedAudioQuiescent();
   resetPhase_.store(ResetPhase::Idle,std::memory_order_release);
  }
  bool rendered=false;
  if(manager){
   synthyboy::mpc::FlushDenormalsScope denormals;
   rendered=renderAudioBlock(io_,*manager,ctx);
  }
  if(rendered)return;
  SBEQ_COUNT(ProcessFallbacks);
  {static std::atomic<bool> first{true};if(first.exchange(false))SBEQ_RT(manager?"process: first io failure, silence":"process: first call without manager, silence",ctx.numFrames,ctx.numInputs);}
  silence();
 }
};
namespace {
VstIntPtr dispatchSdk(AEffect* effect,VstInt32 opcode,VstInt32 index,VstIntPtr value,void* ptr,float opt){
 if(opcode==effSetChunk){
  using namespace synthyboy::mpc;
  auto* plugin=static_cast<mpc::Plugin*>(effect->object);
  constexpr int first=slotProxyIndex(FlatTiltSlope);
  constexpr auto count=synthyboy::dsp::eq_parameters::capacity+1;
  std::array<bool,count> present{};
  std::vector<std::uint8_t> cleaned;
  const auto* bytes=static_cast<const std::uint8_t*>(ptr);
  constexpr std::string_view transient[]={
   "act_undo","act_redo","act_ab_copy","act_band_add","act_band_delete",
   "act_band_duplicate","act_band_split","selected_solo","sidechain_listen",
   "out_autoGainCapture","act_zoom_in","act_zoom_out","act_chip_prev",
   "act_chip_next","view_sketch","match_capture_source",
   "match_capture_reference","match_generate","match_apply","match_clear"
  };
  const auto mark=[&](std::string_view id,const std::uint8_t* values,std::size_t length){
   for(std::size_t i=0;i<count;++i)if(plugin->param(first+int(i)).id==id){present[i]=true;break;}
   if(std::find(std::begin(transient),std::end(transient),id)==std::end(transient)||
      std::all_of(values,values+length,[](auto byte){return byte==0;}))return;
   // These boolean actions are UI events. The SDK calls parameterChanged
   // while parsing, before audio can trigger the state reset handshake.
   if(cleaned.empty())cleaned.assign(bytes,bytes+value);
   std::fill_n(cleaned.begin()+(values-bytes),length,0);
  };
  try{
   if(value<=0||!validSdkChunk(ptr,std::size_t(value),mark))return 0;
  }catch(const std::bad_alloc&){return 0;}
  // Old projects omit these appended parameters. The SDK otherwise keeps
  // the previous project's slopes when loading into a reused effect.
  for(std::size_t i=0;i<count;++i)if(!present[i])plugin->set(first+int(i),0.f);
  return mpc::detail::dispatcher(effect,opcode,index,value,cleaned.empty()?ptr:cleaned.data(),opt);
 }
 return mpc::detail::dispatcher(effect,opcode,index,value,ptr,opt);
}
}
extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host){
 if(host&&host(nullptr,audioMasterVersion,0,0,nullptr,0.f)==0)return nullptr;
 auto* effect=mpc::detail::createEffect(new SynthyBoyEQ(),host);
 if(effect)effect->dispatcher=&dispatchSdk;
 return effect;
}
#if defined(__APPLE__)
extern "C" MPC_EXPORT AEffect* main_macho(audioMasterCallback host){return VSTPluginMain(host);}
#endif


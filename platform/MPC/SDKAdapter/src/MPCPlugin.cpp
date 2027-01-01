// Fixed-slot EQ effect using the official SDK. Its latency is that of the active stages and changes only while the transport is stopped.
// SDK atomics are the host-request mailbox; PresetManager owns accepted configuration.
// The selected-band controls mirror stable per-slot host parameters.
#include "mpc_plugin.h"
#include <SDKAdapter/ChunkValidation.h>
#include <SDKAdapter/StereoAudioIO.h>
#include <SDKAdapter/BandBinding.h>
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/HostParams.h>
#include <SDKAdapter/GraphHostEdit.h>
#include <SDKAdapter/HostEdits.h>
#include <SDKAdapter/QLinks.h>
#include <SDKAdapter/FactoryPrograms.h>
#include <SDKAdapter/HostControlChanges.h>
#include <SDKAdapter/HostBridge.h>
#include <SDKAdapter/EditGestures.h>
#include <SDKAdapter/HostValueText.h>
#include <SDKAdapter/AnalyzerMailbox.h>
#include <SDKAdapter/EQActions.h>
#include <SDKAdapter/ChoiceListSession.h>
#include <SDKAdapter/StoppedSwap.h>
#include <SDKAdapter/AutoGainMeasure.h>
#include <SDKAdapter/DevLog.h>
#include <SDKAdapter/PrepareGuard.h>
#include <SDKAdapter/HostImageCache.h>
#include <SDKAdapter/DenormalScope.h>
#include <cstdlib>
#include <mutex>
#include <stdexcept>
#include <pthread.h>
#if defined(__linux__)
#include <sched.h>
#include <unistd.h>
#endif
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
#include <SDKAdapter/MpcKitAnalyzer.h>
#include <SDKAdapter/GraphInteraction.h>
#endif
#include <atomic>
#include <thread>
#include <chrono>
#include <tuple>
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
 synthyboy::mpc::AliasWrites aliasWrites_,plainWrites_;   // edits to record / values the host is only told
 synthyboy::mpc::AliasWrites ownWrites_;                  // edits that did not come through the numbered parameter: never automation
 synthyboy::mpc::HostEdits hostEdits_;   // control thread
 inline static thread_local const SynthyBoyEQ* loading_=nullptr;
 bool loaded_=false;   // a state load that the control worker has not taken in yet; guarded by programMutex_
 // The program of the MPC's preset selector. A host may select the program of a project once more after it has loaded the state; that
 // would throw away the edits, so the first selection of the loaded program changes nothing (the same protection as in SynthyBoy).
 std::atomic<int> program_{0},restoredProgram_{-1};
 std::atomic<std::chrono::steady_clock::rep> restoredAt_{0};
 std::mutex programMutex_;   // the control worker takes a program or a stored state in whole
 std::size_t selectedSlot()const noexcept{
  return static_cast<std::size_t>(std::lround(getNormalised(selectionIndex)*(slots-1)));
 }
 // The aliases take the values of the selected band. The control worker tells the host each one that changed: the controls of the pages and the
 // data wheel go on from the value the host knows.
 void refreshProxies(){
  namespace m=synthyboy::mpc;
  const auto* previous=refreshing_;refreshing_=this;
  const auto slot=selectedSlot();
  const auto follow=[&](int alias,int source){
   const auto value=getNormalised(source);
   if(getNormalised(alias)==value)return;
   setNormalised(alias,value);
   if(loading_!=this)plainWrites_.mark(alias);
  };
  for(int f=0;f<fields;++f)follow(proxyBase+f,m::bandHostIndex(slot,f));
  for(std::size_t f=0;f<m::dynamicFieldCount;++f)follow(m::dynamicProxyBase+int(f),m::dynamicHostIndex(slot,f));
  for(std::size_t f=0;f<m::extraFieldCount;++f)follow(m::extraProxyBase+int(f),m::extraHostIndex(slot,f));
  for(int f=0;f<m::SlotCount;++f)follow(m::slotProxyIndex(m::SlotIndex(f)),m::slotHostIndex(slot,m::SlotIndex(f)));
  follow(m::dynamicStereoLinkProxyIndex,m::dynamicStereoLinkIndex(slot));
  refreshing_=previous;
 }
 static int bandControlIndex(std::size_t slot,int field) noexcept {
  return field==fields?synthyboy::mpc::slotHostIndex(slot,synthyboy::mpc::FlatTiltSlope)
                      :synthyboy::mpc::bandHostIndex(slot,field);
 }
 static constexpr int qProxy=proxyBase+int(synthyboy::plugin::BandParameter::Q);
 static constexpr int tiltProxy=synthyboy::mpc::slotProxyIndex(synthyboy::mpc::FlatTiltSlope);
 // The EQ page shows the tilt slope for Flat Tilt and Q for every other type. A dial that a band change has just hidden keeps the
 // data wheel, and the Q-Links are fixed, so the host can still write the hidden one.
 bool hiddenByType(int alias)const noexcept{
  if(alias!=qProxy&&alias!=tiltProxy)return false;
  const auto type=getNormalised(synthyboy::mpc::bandHostIndex(selectedSlot(),int(synthyboy::plugin::BandParameter::Type)));
  const auto shown=synthyboy::mpc::BandBinding::edit({},synthyboy::plugin::BandParameter::Type,type);
  return shown&&(shown->type==synthyboy::dsp::FilterType::FlatTilt)==(alias==qProxy);
 }
 bool ofSelectedBand(int index)const noexcept{return ofBand(index,selectedSlot());}
 static bool ofAnyBand(int index)noexcept{for(std::size_t s=0;s<slots;++s)if(ofBand(index,s))return true;return false;}
 static bool ofBand(int index,std::size_t slot)noexcept{
  namespace m=synthyboy::mpc;
  const auto within=[index](int start,int count){return index>=start&&index<start+count;};
  return within(m::bandHostIndex(slot,0),fields)||within(m::dynamicHostIndex(slot,0),int(m::dynamicFieldCount))
   ||within(m::extraHostIndex(slot,0),int(m::extraFieldCount))||within(m::slotHostIndex(slot,m::SlotIndex(0)),int(m::SlotCount))
   ||index==m::dynamicStereoLinkIndex(slot);
 }
 void writeFromAlias(int target,int alias){
  if(loading_!=this&&hiddenByType(alias)){
   refreshProxies();plainWrites_.mark(alias);   // the control thread tells the host the value that stays
   return;
  }
  const auto value=getNormalised(alias);
  if(getNormalised(target)==value)return;
  if(loading_!=this)ownWrites_.mark(target);
  setNormalised(target,value);
  if(loading_!=this)aliasWrites_.mark(target);   // a state load is no edit
 }
 void sendEdit(synthyboy::mpc::HostEdits::Call call,int index){
  using Call=synthyboy::mpc::HostEdits::Call;
  if(call==Call::Value)notifyHostParameterChanged(index);
  else if(host_&&effect_)host_(effect_,call==Call::Begin?audioMasterBeginEdit:audioMasterEndEdit,index,0,nullptr,0.f);
 }
 // A user edit of one band (list, Q-Link, graph, band button): reported so that the host can record it as automation.
 // Undo, recall, match, sketch and mirrored values use the plain notification: they are not recorded.
 void reportEdit(int index){hostEdits_.changed(index,synthyboy::mpc::HostEdits::Clock::now(),[this](auto call,int i){sendEdit(call,i);});}
 // A program, preset, Undo or A/B change moves a hundred values and more. Told in one go, the first 116 stopped the audio of MPC OS for 10 ms
 // (measured on Key 61, platform/MPC/UI/Compatibility/README.md), so the control worker tells a few in each of its 5 ms cycles.
 static constexpr int toldPerCycle=8;
 void publishPlainWrites(){
  const auto* previous=refreshing_;refreshing_=this;
  plainWrites_.take([this](int index){notifyHostParameterChanged(index);},toldPerCycle);
  refreshing_=previous;
 }
 // A press of the skin's list keys (HostView.h): a field opens its list, a row applies its choice, the page buttons turn the page.
 void listKey(int index,float value){
  namespace m=synthyboy::mpc;
  if(index==m::listPageIndex||value<.25f)return;
  const auto put=[this](int i,float v){
   const auto* previous=refreshing_;refreshing_=this;
   setNormalised(i,v);
   refreshing_=previous;
   plainWrites_.mark(i);
  };
  put(index,0.f);
  const auto showPage=[&](int page){put(m::listPageIndex,float(page)/float(m::listPages-1));};
  if(index<m::listRowBase){
   const int k=index-m::listGateIndex(1)+1;
   if(k>m::choiceListCount)return;
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   overlay_->listOpened(k);
#else
   listSession_.opened(k);
#endif
   showPage(int(std::lround(getNormalised(m::choiceListTargets[k-1])*float(m::choiceListCounts[k-1]-1)))/m::listRows);
   return;
  }
  const int k=listSession_.list();
  if(k<1)return;
  const int count=m::choiceListCounts[k-1],page=int(std::lround(getNormalised(m::listPageIndex)*float(m::listPages-1)));
  if(index>=m::listPrevIndex){showPage(std::clamp(page+(index==m::listNextIndex?1:-1),0,(count-1)/m::listRows));return;}
  const int choice=page*m::listRows+index-m::listRowBase;
  if(choice>=count)return;
  const int target=m::choiceListTargets[k-1];
  const float wanted=float(choice)/float(count-1);
  if(std::abs(getNormalised(target)-wanted)>=1e-4f)editTarget(target,wanted);
  listSession_.chosen();
 }
 // An edit that reached the plugin through another parameter (a row of a list, a Q-Link).
 void editTarget(int target,float value){
  ownWrites_.mark(target);
  setNormalised(target,value);
  (param(target).automatable?aliasWrites_:plainWrites_).mark(target);   // an alias reports its numbered parameter by itself
 }
 synthyboy::mpc::QLinks qLinks_;
 static constexpr int qLinkOf(int index)noexcept{return index>=synthyboy::mpc::qLinkBase&&index<synthyboy::mpc::qLinkBase+synthyboy::mpc::qLinkCount?index-synthyboy::mpc::qLinkBase:-1;}
 void turnQLink(int knob,float value){
  if(const auto edit=qLinks_.write(knob,value,[this](int i){return getNormalised(i);}))editTarget(edit->target,edit->value);
 }
 // Every knob shows the control it turns now. True when the host has to read the names again.
 bool syncQLinks(){
  const auto* previous=refreshing_;refreshing_=this;
  const bool renamed=qLinks_.sync([this](int i){return getNormalised(i);},[this](int knob,float value){
   const int index=synthyboy::mpc::qLinkBase+knob;
   setNormalised(index,value);notifyHostParameterChanged(index);
  });
  refreshing_=previous;
  return renamed;
 }

 void publishAliasWrites(){
  // The EQ panel reads stable slot handles. A list or Q-Link still writes
  // its selected alias, so repaint the stable handle from the control worker.
  const auto* previous=refreshing_;refreshing_=this;
  aliasWrites_.take([this](int index){reportEdit(index);});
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
 using DynamicStereoLinkValues=synthyboy::mpc::DynamicStereoLinkValues;
 DynamicStereoLinkValues readDynamicStereoLinks()const noexcept{
  DynamicStereoLinkValues values{};
  for(std::size_t slot=0;slot<slots;++slot)values[slot]=getNormalised(synthyboy::mpc::dynamicStereoLinkIndex(slot));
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
 std::atomic<bool> stopped_{false},playing_{false};   // audio: the host reports a valid transport that stands / runs
 synthyboy::mpc::SwapFade fade_;                      // audio: around a structural swap
 std::unique_ptr<synthyboy::mpc::AutoGainMeasure> measure_;
 synthyboy::mpc::StereoAudioIO io_;
 synthyboy::mpc::AnalyzerScene analyzer_;
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
 std::unique_ptr<synthyboy::mpc::AnalyzerOverlayInstance> overlay_=std::make_unique<synthyboy::mpc::AnalyzerOverlayInstance>();
 synthyboy::mpc::ChoiceListSession& listSession_=overlay_->listSession;
 int overlaySlot_=-1;
#else
 synthyboy::mpc::ChoiceListSession listSession_;
#endif
 static constexpr int overlayIndex=proxyBase+fields;
#ifndef SYNTHYBOYEQ_MPCKIT_OVERLAY
 synthyboy::mpc::AnalyzerMailbox analyzerMailbox_;
#endif
 static constexpr int analyzerModeIndex=overlayIndex+1;
 static constexpr int matchBase=analyzerModeIndex+14;
 // Button releases can arrive before the control worker polls a pressed value.
 std::atomic<unsigned> matchPulses_{0};
 static constexpr unsigned matchPulseMask=(1u<<2)|(1u<<6)|(1u<<7);
 // Momentary toolbar and view buttons, latched for the same reason.
 static constexpr int momentaryButtons[]={
  synthyboy::mpc::actionHostBase+synthyboy::mpc::ActUndo,synthyboy::mpc::actionHostBase+synthyboy::mpc::ActRedo,synthyboy::mpc::actionHostBase+synthyboy::mpc::ActAbCopy,
  synthyboy::mpc::actionHostBase+synthyboy::mpc::ActBandAdd,synthyboy::mpc::actionHostBase+synthyboy::mpc::ActBandDelete,synthyboy::mpc::actionHostBase+synthyboy::mpc::ActBandDuplicate,
  synthyboy::mpc::actionHostBase+synthyboy::mpc::ActBandSplit,synthyboy::mpc::viewIndex(synthyboy::mpc::ActZoomIn),synthyboy::mpc::viewIndex(synthyboy::mpc::ActZoomOut),
  synthyboy::mpc::viewIndex(synthyboy::mpc::ActChipPrev),synthyboy::mpc::viewIndex(synthyboy::mpc::ActChipNext),synthyboy::mpc::actViewFitIndex};
 synthyboy::mpc::MomentaryPresses<std::size(momentaryButtons)> presses_;
 static std::size_t momentaryButton(int index)noexcept{return std::size_t(std::find(std::begin(momentaryButtons),std::end(momentaryButtons),index)-std::begin(momentaryButtons));}
 static_assert(matchBase==183,"Keep analyzer ABI stable");
 static_assert(matchBase+9==synthyboy::mpc::dynamicExtraBase,"Dynamic block follows the match block");
 using AnalyzerSettings=synthyboy::mpc::AnalyzerSettings;
 AnalyzerSettings readAnalyzerSettings()const noexcept{
  // Plain values: the ranges and choices stand once, in HostParams.h.
  const auto value=[&](int i){return double(get(analyzerModeIndex+i));};
  const auto step=[&](int i){return unsigned(getInt(analyzerModeIndex+i));};
  AnalyzerSettings s;
  s.source=step(1);s.smoothing=value(2);s.tilt=value(3);s.range=value(4);s.freeze=getBool(analyzerModeIndex+5);s.peakHold=getBool(analyzerModeIndex+6);
  s.bandsPerOctave=step(7);s.speed=value(8);s.palette=step(9);s.decay=value(10);s.angle=value(11);
  s.fftSize=1024u<<step(12);s.window=static_cast<synthyboy::dsp::WindowFunction>(step(13));
  const auto view=[](synthyboy::mpc::ViewParam p){return synthyboy::mpc::viewIndex(p);};
  s.rtaWeighting=unsigned(getInt(view(synthyboy::mpc::AnaRtaWeighting)));s.rtaAverageMs=get(view(synthyboy::mpc::AnaRtaAverage));s.compare=unsigned(getInt(view(synthyboy::mpc::AnaCompare)));
  return s;
 }
 // Graph view of the toolbar (HostView.h): the overlay reads no host parameters, so the worker publishes this in every frame.
 synthyboy::mpc::GraphView readView(std::uint32_t selected)const noexcept{
  namespace m=synthyboy::mpc;
  m::GraphView v;
  const auto choice=[&](m::ViewParam p,int count){return std::clamp(int(std::lround(double(getNormalised(m::viewIndex(p)))*(count-1))),0,count-1);};
  const auto on=[&](m::ViewParam p){return getNormalised(m::viewIndex(p))>=.5f;};
  v.rangeDb=m::viewRanges[choice(m::ViewRange,4)];v.zoom=m::viewZooms[choice(m::ViewZoom,7)];v.pan=double(getNormalised(m::viewIndex(m::ViewPan)));
  v.piano=on(m::ViewPiano);v.sketch=on(m::ViewSketch);v.fullscreen=on(m::ViewFullscreen);v.multi=on(m::ViewMulti);v.spectrum=on(m::ViewSpectrum);v.keys=on(m::ViewKeys);
  v.spectral=getNormalised(m::pageViewBase+m::ViewDynamic)>=.5f;
  v.scaleRoot=choice(m::ViewScaleRoot,12);v.scaleMask=m::scaleMask(choice(m::ViewScale,m::scaleCount),v.scaleRoot);
  v.selected=selected;return v;
 }
 void publishAnalyzer(){
  SBEQ_STACK("publishAnalyzer");
  // The frame (420 KB) is written straight into the mailbox slot: never a stack object or a returned temporary.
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
  i.latencySamples=static_cast<int>(synthyboy::mpc::latencyBudget(44100.,synthyboy::plugin::PluginConfig{}));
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
 // The queue of the analyzer holds 93 ms. The design of a phase filter can take longer, and a gap in the stream starts the spectrum and the
 // waterfall anew. Control thread, during the commits of this manager.
 void keepAnalyzing(Manager& manager){manager.duringDesign([this,&manager]{analyzer_.drain(manager,16);});}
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
   auto b=Binding::decode(next.bands[s].value_or(Band{}),values[s]);
   if(!b)return false;
   next.bands[s]=*b;
  }
  return true;
 }
 PageValues readPages()const noexcept{
  PageValues values{};for(std::size_t i=0;i<values.size();++i)values[i]=getNormalised(static_cast<int>(synthyboy::mpc::pageHostBase+i));return values;
 }
 // Dynamic configs are rebuilt from the seven host values, so the extras (slope, detector, mode ...) follow every rebuild.
 static bool applyDynamicAll(Config& next,const DynamicValues& dynamics,const ExtraValues& extras,const Extra2Values& extras2,const DynamicStereoLinkValues& links){
  if(!(synthyboy::mpc::applyDynamicHost(next,dynamics)&&synthyboy::mpc::applyExtraHost2(next,extras,extras2)))return false;
  synthyboy::mpc::applyDynamicStereoLinks(next,links);return true;
 }
 // What the control loop knows beyond the accepted state; it outlives a restart of the loop.
 // Survives a restart of the loop. The undo history does as well, so the group numbers must not start again.
 struct WorkerSession{double measuredDb=0;synthyboy::mpc::EditGestures gestures;};
 unsigned abSlot_=0;   // the A/B slot in use: the worker's, and prepare's while no worker runs
 // Thread entry: an exception must never reach std::terminate (it would take the host process down), and it must not leave the controls
 // dead either: the loop starts again from the state the engine accepted, and the settings readout shows Rejected until the next edit.
 void run(HostValues last,PageValues lastPages,DynamicValues lastDynamics,LimiterValues lastLimiter,ExtraValues lastExtras,Extra2Values lastExtras2,AdvValues lastAdv,DynamicStereoLinkValues lastDynamicLinks,std::optional<synthyboy::mpc::Structural> rejected,double measuredDb){
  WorkerSession session{measuredDb,{}};
  for(unsigned failures=0;;++failures){
   try{runLoop(last,lastPages,lastDynamics,lastLimiter,lastExtras,lastExtras2,lastAdv,lastDynamicLinks,rejected,session,failures>0);return;}
   catch(const std::exception& e){SBEQ_LOG(Error,"control worker: exception %s, worker restarts",e.what());(void)e;}
   catch(...){SBEQ_LOG(Error,"control worker: unknown exception, worker restarts");}
   for(unsigned waited=0;waited<(10u<<std::min(failures,7u));waited+=5){
    if(stop_.load(std::memory_order_acquire))return;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
   }
  }
 }
 void runLoop(HostValues last,PageValues lastPages,DynamicValues lastDynamics,LimiterValues lastLimiter,ExtraValues lastExtras,Extra2Values lastExtras2,AdvValues lastAdv,DynamicStereoLinkValues lastDynamicLinks,std::optional<synthyboy::mpc::Structural> rejected,WorkerSession& session,bool recovering){
  double& measuredDb=session.measuredDb;
  dropRealtimePolicy();SBEQ_THREAD_INIT();SBEQ_HOOK_CHECK("worker start");SBEQ_STACK("control worker run entry");SBEQ_LOG(Info,"control worker started");[[maybe_unused]] int sbeqIter=0;
  namespace mpcns=synthyboy::mpc;
  const auto readParameter=[this](int index){return getNormalised(index);};
  bool lastMono=getNormalised(mpcns::actionHostBase+mpcns::ActMono)>=.5f;
  float lastOutDelta=manager_->state().output.delta?1.f:0.f;   // after a restart of the worker the engine may still play it
  if(recovering){
   // Edits accepted before the failure are the baseline; host values that differ from them are applied again.
   mpcns::HostSnapshot accepted;accepted.bands=readHost();accepted.pages=readPages();accepted.dynamics=readDynamics();accepted.limiter=readLimiter();accepted.extras=readExtras();accepted.extras2=readExtras2();accepted.adv=readAdv();accepted.dynamicStereoLinks=readDynamicStereoLinks();
   mpcns::encodeState(manager_->state(),accepted);
   last=accepted.bands;lastPages=accepted.pages;lastDynamics=accepted.dynamics;lastLimiter=accepted.limiter;lastExtras=accepted.extras;lastExtras2=accepted.extras2;lastAdv=accepted.adv;lastDynamicLinks=accepted.dynamicStereoLinks;lastMono=accepted.mono;
   if(measure_)measure_->stop();
  }
  mpcns::HostControlChanges::Reader hostControls(readParameter);
  auto& gestures=session.gestures;gestures.close();
  // A refused set of changes is tried again part by part: automation of a valid control must not be lost beside an impossible band.
  constexpr std::size_t wholeSet=mpcns::HostControlChanges::parts;
  std::size_t retryPart=wholeSet;std::uint64_t retryGroup=0;
  // Rejected ends when the refused part is edited again, or 1 s after the refusal if any other edit was accepted meanwhile
  //: beside running automation it would otherwise vanish at once.
  std::size_t refusedPart=wholeSet;mpcns::EditGestures::Clock::time_point refusedAt{};bool acceptedSince=false;
  bool editRefused=recovering;    // the last host edit was invalid and was taken back; shown until the next accepted edit
  bool replay=recovering;
  bool curveDirty=true;
  // Toolbar actions: counted by the host callback, executed on the control thread, never in the audio thread.
  // Presses present at start / after a state load are dropped, so a restored value is never executed.
  const auto actionIndex=[](int a){return mpcns::actionHostBase+a;};
  const auto rebaseActions=[&]{
   const auto release=[&](int index){if(getNormalised(index)>=.5f){setNormalised(index,0);notifyHostParameterChanged(index);}};
   for(int index:momentaryButtons)release(index);
   release(actionIndex(mpcns::ActSolo));
   presses_.clear();
  };
  rebaseActions();
  unsigned& abSlot=abSlot_;
  // slots = monitor off. After a restart the engine may still play one: any other value makes the loop send the off command.
  std::size_t soloSlot=recovering?slots+1:slots,listenSlot=soloSlot;
  bool reassert=false;       // a rebuilt engine forgets solo / listen: they are sent again
  bool reassertSolo=false,reassertListen=false;
  bool swapInFlight=recovering&&next_;   // a structural swap was offered to the audio thread and is not acknowledged yet
  bool capturing=false;      // auto gain measurement running
  bool compensate=false;     // a finished measurement waits for a free engine
  std::optional<synthyboy::mpc::Structural> offered;
  const auto setFlag=[&](int a,bool on){const float v=on?1.f:0.f;setNormalised(actionIndex(a),v);notifyHostParameterChanged(actionIndex(a));};
  const auto hostSettled=[&]{return readHost()==last&&readPages()==lastPages&&readDynamics()==lastDynamics&&readLimiter()==lastLimiter&&readExtras()==lastExtras&&readExtras2()==lastExtras2&&readDynamicStereoLinks()==lastDynamicLinks&&!mpcns::advEditDiffers(readAdv(),lastAdv);};
  const auto put=[&](int index,float value){if(getNormalised(index)!=value){setNormalised(index,value);notifyHostParameterChanged(index);}};
  put(mpcns::advIndex(mpcns::OutAutoGainCapture),0.f);put(mpcns::advIndex(mpcns::SidechainListen),0.f);put(mpcns::advIndex(mpcns::SpectralDelta),0.f);put(mpcns::outDeltaIndex,0.f);   // transient: a flag stored in a project is never executed
  put(synthyboy::mpc::viewIndex(synthyboy::mpc::ViewSketch),0.f);
  const auto resetMatchActions=[&]{
   matchPulses_.store(0,std::memory_order_release);
   for(int i:{0,1,2,6,7})put(matchBase+i,0.f);
  };
  resetMatchActions();
  const auto cancelFit=[&]{return stop_.load(std::memory_order_acquire)||resetPhase_.load(std::memory_order_acquire)!=ResetPhase::Idle;};
  bool displayUpdatePending=false;
  bool advDisplayDirty=true;
  mpcns::Structural shownRequest;   // the structural request adv_state was last computed for
  // The limiter settings that decide its delay: a change is rebuilt once it has rested, a refused one is not built again.
  const auto limiterTopology=[&]{const auto& l=manager_->state().limiter;return std::make_tuple(l.enabled,l.mode,l.lookaheadMs);};
  auto shownTopology=limiterTopology();
  std::chrono::steady_clock::time_point topologySince{};
  std::optional<decltype(shownTopology)> refusedTopology;
  // Display parameters (plugin to host): applied latency and its breakdown, applied / pending / rejected state, auto gain value.
  const auto refreshAdvDisplay=[&]{
   const auto& s=manager_->state();
   const auto& running=manager_->running();
   const auto info=mpcns::latencyBreakdown(running.advanced,manager_->latency());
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
   const bool pending=request!=mpcns::structuralOf(running.advanced)||manager_->latencyPending()||mpcns::slopeRequestPending(s,requested.extras2);
   const bool refused=(rejected&&*rejected==request)||(refusedTopology&&*refusedTopology==limiterTopology());
   const float state=editRefused||(pending&&refused)?2.f:pending?1.f:0.f;
   put(mpcns::advIndex(mpcns::AdvState),mpcns::advNorm(mpcns::AdvState,state));
  };
  // Graph view: multi-select model (BandSelection, control thread), zoom / chip / sketch flags and the chip page that follows the selected band.
  synthyboy::dsp::BandSelection selection;
  mpcns::NewBands newBands;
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
   const auto put=[&](int index,float value){if(getNormalised(index)!=value){setNormalised(index,value);plainWrites_.mark(index);}};
   gestures.close();editRefused=false;advDisplayDirty=true;
   if(replaceBank)invalidateBank();
   // A structural choice without effect is no edit, so lastAdv can be behind the host there.
   for(int i=0;i<mpcns::AdvCount;++i)if(mpcns::advFields[i].role=='S')lastAdv[i]=getNormalised(mpcns::advBase+i);
   mpcns::HostSnapshot snap;snap.bands=last;snap.pages=lastPages;snap.dynamics=lastDynamics;snap.limiter=lastLimiter;snap.extras=lastExtras;snap.extras2=lastExtras2;snap.adv=lastAdv;snap.dynamicStereoLinks=lastDynamicLinks;
   mpcns::encodeState(manager_->state(),snap);
   for(std::size_t s=0;s<slots;++s){
    for(int f=0;f<fields;++f)if(snap.bands[s][f]!=last[s][f])put(mpcns::bandHostIndex(s,f),snap.bands[s][f]);
    for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)if(snap.dynamics[s][f]!=lastDynamics[s][f])put(mpcns::dynamicHostIndex(s,f),snap.dynamics[s][f]);
    for(std::size_t f=0;f<mpcns::extraFieldCount;++f)if(snap.extras[s][f]!=lastExtras[s][f])put(mpcns::extraHostIndex(s,f),snap.extras[s][f]);
    for(int f=0;f<mpcns::SlotCount;++f)if(snap.extras2[s][f]!=lastExtras2[s][f])put(mpcns::slotHostIndex(s,mpcns::SlotIndex(f)),snap.extras2[s][f]);
    if(snap.dynamicStereoLinks[s]!=lastDynamicLinks[s])put(mpcns::dynamicStereoLinkIndex(s),snap.dynamicStereoLinks[s]);
   }
   for(int i=0;i<mpcns::AdvCount;++i)if(snap.adv[i]!=lastAdv[i])put(mpcns::advBase+i,snap.adv[i]);
   for(std::size_t i=0;i<snap.pages.size();++i)if(snap.pages[i]!=lastPages[i])put(int(mpcns::pageHostBase+i),snap.pages[i]);
   for(std::size_t i=0;i<snap.limiter.size();++i)if(snap.limiter[i]!=lastLimiter[i])put(mpcns::limiterHostBase+int(i),snap.limiter[i]);
   last=snap.bands;lastPages=snap.pages;lastDynamics=snap.dynamics;lastLimiter=snap.limiter;lastExtras=snap.extras;lastExtras2=snap.extras2;lastAdv=snap.adv;lastDynamicLinks=snap.dynamicStereoLinks;
   if(lastMono!=snap.mono){lastMono=snap.mono;setFlag(mpcns::ActMono,lastMono);}
   curveDirty=true;refreshProxies();displayUpdatePending=true;
  };
  const auto selectedId=[&]{const auto& b=manager_->state().bands[selectedSlot()];return b?b->id:0u;};
  // Bank edits (add / delete / duplicate / split) stage against the accepted host values and commit as one transaction.
  // `added`: the slots that got a new band, beside `target`.
  const auto commitBank=[&](const mpcns::HostBank& bank,std::size_t target,bool focus=true,std::uint32_t added=0)->bool{
   if(!hostSettled())return false;
   const auto from=selectedId();
   auto next=manager_->state();
   if(!applyValues(next,bank.bands,&last))return false;
   // A factory slot is still occupied in the fixed host array. Reusing its
   // old id would redirect an in-flight gesture to the newly created band.
   for(std::size_t s=0;s<slots;++s)if(auto& b=next.bands[s];b&&(s==target||(added>>s&1u)))b->id=0;
   if(!(applyDynamicAll(next,bank.dynamics,bank.extras,bank.extras2,bank.dynamicStereoLinks)&&mpcns::applyAutoGain(next,lastAdv,currentFs(),measuredDb)&&hostSettled()&&manager_->commitLivePadded(next)))return false;
   editRefused=false;advDisplayDirty=true;
   const auto edit=[&](int index,float value){if(getNormalised(index)!=value){setNormalised(index,value);reportEdit(index);}};
   for(std::size_t s=0;s<slots;++s){
    for(int f=0;f<fields;++f)if(bank.bands[s][f]!=last[s][f])edit(mpcns::bandHostIndex(s,f),bank.bands[s][f]);
    for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)if(bank.dynamics[s][f]!=lastDynamics[s][f])edit(mpcns::dynamicHostIndex(s,f),bank.dynamics[s][f]);
    for(std::size_t f=0;f<mpcns::extraFieldCount;++f)if(bank.extras[s][f]!=lastExtras[s][f])edit(mpcns::extraHostIndex(s,f),bank.extras[s][f]);
    for(int f=0;f<mpcns::SlotCount;++f)if(bank.extras2[s][f]!=lastExtras2[s][f])edit(mpcns::slotHostIndex(s,mpcns::SlotIndex(f)),bank.extras2[s][f]);
    if(bank.dynamicStereoLinks[s]!=lastDynamicLinks[s])edit(mpcns::dynamicStereoLinkIndex(s),bank.dynamicStereoLinks[s]);
   }
   last=bank.bands;lastDynamics=bank.dynamics;lastExtras=bank.extras;lastExtras2=bank.extras2;lastDynamicLinks=bank.dynamicStereoLinks;reassert=true;
   for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)lastPages[f]=bank.dynamics[0][f];
   if(focus)newBands.added(manager_->state().bands,target,from);
   if(focus)put(selectionIndex,float(target)/float(slots-1));
   curveDirty=true;refreshProxies();displayUpdatePending=true;
   return true;
  };
  const auto currentBank=[&]{mpcns::HostBank bank;bank.bands=last;bank.dynamics=lastDynamics;bank.extras=lastExtras;bank.extras2=lastExtras2;bank.dynamicStereoLinks=lastDynamicLinks;return bank;};
  // For Undo, Redo and A/B: the estimated gain belongs to the bands as they are now, automation included.
  const auto settle=[&](Config& c){if(c.autoGainEnabled&&c.autoGainMode==0)c.output.autoGainDb=mpcns::estimatedCompensation(c,currentFs());};
  // One dispatcher; returns after at most one action per tick. While the engine still takes in the edit before, a press waits.
  const auto runActions=[&]{
   const auto pressed=[&](int a){return presses_.waiting(momentaryButton(actionIndex(a)))&&manager_->acceptsPaddedEdit()&&hostSettled();};
   const auto done=[&](int a){setFlag(a,false);presses_.take(momentaryButton(actionIndex(a)));};
   const auto history=[&](int a){
    const auto bands=manager_->state().bands;const auto slot=selectedSlot();
    const auto group=selection.bits();const bool grouped=isMulti()&&lastMulti;
    if(a==mpcns::ActUndo?manager_->undoLivePadded(settle):manager_->redoLivePadded(settle)){
     publish();
     const auto& now=manager_->state().bands;
     const auto next=newBands.selected(bands,now,slot,a==mpcns::ActUndo);
     put(selectionIndex,float(next)/float(slots-1));
     if(grouped){mpcns::reselectGroup(selection,group,bands,now,next);lastMulti=true;}
    }
    done(a);
   };
   for(const int a:{int(mpcns::ActUndo),int(mpcns::ActRedo)})if(pressed(a)){history(a);return;}
   if(pressed(mpcns::ActAbCopy)){manager_->saveAB(1-abSlot);done(mpcns::ActAbCopy);return;}
   float abValue;
   {std::lock_guard<std::mutex> lock(programMutex_);if(loaded_)return;abValue=getNormalised(actionIndex(mpcns::ActAbSlot));}   // a loaded side is no switch
   if(unsigned(std::lround(abValue))!=abSlot&&manager_->acceptsPaddedEdit()){
    // Switching A/B keeps the state being left in its slot; a slot that was never stored takes over the current state.
    const unsigned to=unsigned(std::lround(abValue));
    manager_->saveAB(abSlot);
    if(manager_->hasAB(to)){if(manager_->recallLivePaddedAB(to,settle))publish();else{setNormalised(actionIndex(mpcns::ActAbSlot),float(abSlot));notifyHostParameterChanged(actionIndex(mpcns::ActAbSlot));return;}}
    else{manager_->saveAB(to);invalidateBank();}
    abSlot=to;
   }
   const auto slot=selectedSlot();
   const auto bankAction=[&](int a,auto&& edit){
    if(!pressed(a))return false;
    auto bank=currentBank();const auto target=edit(bank);
    // A host write that arrived in between is taken in first; the press waits for the next tick.
    if(target&&!commitBank(bank,*target==slots?slot:*target,*target!=slots)&&!hostSettled())return true;
    done(a);return true;
   };
   if(bankAction(mpcns::ActBandAdd,[&](mpcns::HostBank& b)->std::optional<std::size_t>{return mpcns::hostAddBand(b);}))return;
   if(bankAction(mpcns::ActBandDelete,[&](mpcns::HostBank& b)->std::optional<std::size_t>{return mpcns::hostEraseBand(b,slot)?std::optional<std::size_t>{slots}:std::nullopt;}))return;
   if(bankAction(mpcns::ActBandDuplicate,[&](mpcns::HostBank& b){return mpcns::hostDuplicateBand(b,slot);}))return;
   if(bankAction(mpcns::ActBandSplit,[&](mpcns::HostBank& b){return mpcns::hostSplitBand(b,slot,getNormalised(actionIndex(mpcns::ActSplitMode))>=.5f);}))return;
   const bool mono=getNormalised(actionIndex(mpcns::ActMono))>=.5f;
   if(mono!=lastMono&&manager_->acceptsPaddedEdit()){
    auto next=manager_->state();
    if(synthyboy::mpc::PageBinding::editConfig(next,"StereoWidth","mono",mono?1.:0.)&&manager_->commitLivePadded(next))publish(false);
    else setFlag(mpcns::ActMono,lastMono);
    lastMono=getNormalised(actionIndex(mpcns::ActMono))>=.5f;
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
   if(listen&&getNormalised(mpcns::dynamicHostIndex(slot,mpcns::dynamicFieldCount-1))<.5f){
    put(mpcns::advIndex(mpcns::SidechainListen),0.f);   // bypassed dynamics have no detector signal: Listen would only mute the output
   }else if(listen&&(reassertListen||listenSlot!=slot)){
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
    if(const auto compensation=measure_->compensationDb()){measuredDb=*compensation;compensate=true;}
   }
   if(compensate&&manager_->acceptsPaddedEdit()){
    compensate=false;auto next=manager_->state();
    if(mpcns::applyAutoGain(next,lastAdv,currentFs(),measuredDb)&&manager_->commitLivePadded(next)){advDisplayDirty=true;curveDirty=true;}
   }
  };
  const auto zoomIndex=[&]{return std::clamp(int(std::lround(double(getNormalised(mpcv::viewIndex(mpcv::ViewZoom)))*6)),0,6);};
  bool fitGraph=false;
  const auto runViewActions=[&]{
   const auto pulse=[&](mpcv::ViewParam a){const int i=mpcv::viewIndex(a);const auto button=momentaryButton(i);if(!presses_.waiting(button))return false;put(i,0.f);presses_.take(button);return true;};
   if(pulse(mpcv::ActZoomIn))put(mpcv::viewIndex(mpcv::ViewZoom),float(std::min(6,zoomIndex()+1))/6.f);
   if(pulse(mpcv::ActZoomOut)){const int z=std::max(0,zoomIndex()-1);put(mpcv::viewIndex(mpcv::ViewZoom),float(z)/6.f);if(z==0)put(mpcv::viewIndex(mpcv::ViewPan),.5f);}
   if(const auto button=momentaryButton(mpcv::actViewFitIndex);presses_.waiting(button)){
    put(mpcv::actViewFitIndex,0.f);presses_.take(button);
    put(mpcv::viewIndex(mpcv::ViewRange),1.f/3.f);put(mpcv::viewIndex(mpcv::ViewZoom),0.f);put(mpcv::viewIndex(mpcv::ViewPan),.5f);fitGraph=true;
   }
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
  // Fit the difference between the drawn curve and the present one off the audio thread, and add it in the free slots as one Undo step.
  mpcns::GraphStroke pendingStroke{};
  const auto applySketch=[&](const synthyboy::mpc::GraphEdit& edit){
   const auto sketchIndex=mpcv::viewIndex(mpcv::ViewSketch);
   if(getNormalised(sketchIndex)<.5f)return;
   const auto bank=currentBank();
   const auto vacant=mpcns::hostVacancies(bank);
   if(!vacant)return;   // the graph says why; Sketch stays on
   put(sketchIndex,0.f);   // one stroke per activation
   const auto count=std::size_t(std::clamp(edit.a,0.,128.));
   const auto& state=manager_->state();
   if(count<2)return;
   try{
    synthyboy::mpc::Sketch sketch;
    for(std::size_t i=0;i<count;++i)
     if(const auto present=mpcns::staticResponseDb(manager_->running(),currentFs(),pendingStroke[i].first))sketch.appendPoint(pendingStroke[i].first,pendingStroke[i].second,*present);
    const auto fit=sketch.fit(currentFs(),std::min<std::size_t>(8,vacant),cancelFit);
    if(!fit||cancelFit()||edit.generation!=overlay_->graphEdits.generation())return;
    if(const auto added=mpcns::hostSketchBank(bank,fit->bands,state.staticGainScale))commitBank(added->bank,added->first,true,added->slots);
   }catch(...){SBEQ_LOG(Error,"exception caught in sketch fit/commit");}
  };
#endif
  std::uint64_t lastDisplayRevision=0;
  mpcns::GraphRange graphRange;
  const auto curves=std::make_unique<synthyboy::mpc::CurveCache>();
  synthyboy::plugin::EQTelemetry latestTelemetry{};
  // Pictures for the overlay: an edit is shown sooner than what only follows the sound. The overlay draws 30 or 60 of them in a second.
  constexpr std::chrono::milliseconds editPicture{16},soundPicture{33};
  auto lastPicture=std::chrono::steady_clock::now()-soundPicture,lastRead=lastPicture;
  auto lastRangeStep=lastPicture;
  bool dynamicsMoved=false,edited=true,pictureWaiting=true;
  bool wasPlaying=false;
  float lastMode=-1;
  unsigned lastMatchSignature=0;
  // Automation makes no Undo step (FabFilter Pro-Q: "Undo and redo"). While the transport runs, a write is an edit when it came through an
  // alias, a list or a Q-Link, when the host cannot automate the parameter, or when a finger is on the host's controls.
  // Ways to listen are no step either.
  const auto isEdit=[&](int index,[[maybe_unused]] mpcns::EditGestures::Clock::time_point now){
   if(index==mpcns::advIndex(mpcns::SpectralDelta)||index==mpcns::advIndex(mpcns::StereoMonitor)||index==mpcns::outDeltaIndex)return false;
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   if(overlaySlot_<0||!playing_.load(std::memory_order_acquire)||!param(index).automatable||ownWrites_.marked(index))return true;
   if(ofAnyBand(index))return false;   // the controls of a band write through their aliases, so a finger elsewhere is no sign
   const auto kind=param(index).kind;
   return overlay_->finger.writes(kind==mpc::Param::Kind::Float||kind==mpc::Param::Kind::Int,now);
#else
   return true;
#endif
  };
  // The finger can be seen up to a frame after the first value it wrote: that value becomes part of the step then. The values of the
  // bands that arrive in between are automation and no part of it.
  struct Unclaimed{Config before;std::vector<int> changed;mpcns::EditGestures::Clock::time_point at;};
  std::optional<Unclaimed> unclaimed;
  constexpr std::chrono::milliseconds claimWindow{100};
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
  bool markerReported=false;
  std::optional<synthyboy::mpc::GraphEdit> pendingGraph;
  auto pendingGraphSince=std::chrono::steady_clock::now();
#endif
#ifdef SYNTHYBOYEQ_TEST_FAULT
  // Native test build only: the test passes the address of its own counter, and the loop throws once per count.
  static auto* const testFault=[]{const char* a=std::getenv("SYNTHYBOYEQ_TEST_FAULT");return a?reinterpret_cast<std::atomic<int>*>(std::strtoull(a,nullptr,16)):nullptr;}();
#endif
  while(!stop_.load(std::memory_order_acquire)){
#ifdef SYNTHYBOYEQ_TEST_FAULT
   if(testFault&&testFault->exchange(0))throw std::runtime_error("test fault");
#endif
   if(sbeqIter<3)SBEQ_HOOK_CHECK("worker loop");
   SBEQ_FIRST(sbeqIter,3,Info,"control worker loop iteration %d",sbeqIter);SBEQ_STACK("control worker run loop");SBEQ_TICK();
   if(resetPhase_.load(std::memory_order_acquire)==ResetPhase::Requested){
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
    pendingGraph.reset();
#endif
    invalidateBank();unclaimed.reset();
    gestures.close();editRefused=false;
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
    }
    resetMatchActions();
    analyzer_.reset();analyzer_.resetMatch();synthyboy::mpc::resetInPlace(analyzer_.displayTelemetry());synthyboy::mpc::resetInPlace(latestTelemetry);curveDirty=true;
    publishAnalyzer();
    rebaseActions();
    lastMono=getNormalised(actionIndex(mpcns::ActMono))>=.5f;soloSlot=listenSlot=slots;reassert=reassertSolo=reassertListen=false;
    if(capturing){measure_->stop();capturing=false;}
    put(mpcns::advIndex(mpcns::OutAutoGainCapture),0.f);put(mpcns::advIndex(mpcns::SidechainListen),0.f);put(mpcns::advIndex(mpcns::SpectralDelta),0.f);put(mpcns::outDeltaIndex,0.f);   // transient: never restored from a project
    put(synthyboy::mpc::viewIndex(synthyboy::mpc::ViewSketch),0.f);
    listSession_.reset();
    compensate=false;replay=true;
    continue;
   }
   // Structural swap (latency change): audio takes the offered manager only while the transport is stopped. If the transport started
   // again first, the offer is withdrawn and tried again at the next stop; once audio has switched, the old manager is released here.
   if(swapInFlight){
    if(swap_.pending()&&!stopped_.load(std::memory_order_acquire)&&swap_.withdraw()){next_.reset();swapInFlight=false;}
    else if(swap_.takeRetired()){
     manager_=std::move(next_);swapInFlight=false;rejected.reset();
     if(!stop_.load(std::memory_order_acquire))reportLatency(int(manager_->latency()));
     reassert=true;curveDirty=true;advDisplayDirty=true;displayUpdatePending=true;
     replay=false;
    }
   }
   publishPlainWrites();
   listSession_.poll(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count());
   if(syncQLinks())displayUpdatePending=true;
   if(replay){
    if(manager_->replay())replay=false;
   }else if(!swapInFlight){
    {
     std::lock_guard<std::mutex> lock(programMutex_);
     if(loaded_){
      loaded_=false;
      // A state of the other A/B side goes there; the side in use so far keeps its settings.
      if(const auto side=unsigned(std::lround(getNormalised(actionIndex(mpcns::ActAbSlot))));side!=abSlot){manager_->saveAB(abSlot);abSlot=side;}
     }
     hostControls.update(controlChanges_,readParameter);
    }
    const auto& requested=hostControls.snapshot();
    const auto& pages=requested.pages;
    const auto& dynamics=requested.dynamics;
    const auto& limiter=requested.limiter;
    const auto& extras=requested.extras;
    const auto& extras2=requested.extras2;
    const auto& adv=requested.adv;
    const auto& dynamicLinks=requested.dynamicStereoLinks;
    const float outDelta=requested.outDelta;
    const auto request=mpcns::structuralFrom(adv);
    if(request!=shownRequest){shownRequest=request;advDisplayDirty=true;}
    if(unclaimed){
     const auto now=mpcns::EditGestures::Clock::now();
     std::vector<int> mine;
     for(const int i:unclaimed->changed)if(isEdit(i,now))mine.push_back(i);
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
     if(!mine.empty()&&overlay_->finger.downBefore(unclaimed->at)){
      manager_->insertStep(unclaimed->before,gestures.group(mine,now));gestures.accepted(mine,now);unclaimed.reset();
     }
#endif
     if(unclaimed&&now-unclaimed->at>claimWindow){manager_->carryAB(unclaimed->before,manager_->state());unclaimed.reset();}
    }
    // Keep retrying while the audio thread is busy, even if there is no new SDK write. An edit refused although there was
    // room is invalid: it is taken back, so that it cannot block the edits after it.
    if(requested.bands!=last||pages!=lastPages||dynamics!=lastDynamics||limiter!=lastLimiter||extras!=lastExtras||extras2!=lastExtras2||dynamicLinks!=lastDynamicLinks||outDelta!=lastOutDelta||mpcns::advEditDiffers(adv,lastAdv)){
     auto values=requested.bands;
     // Link L+R: an edit of one half of a split pair is copied to the other half (host values, so the skin shows both).
     if(getNormalised(mpcns::advIndex(mpcns::StereoLink))>=.5f){
      const auto edited=values;
      if(mpcns::mirrorLinked(values,last))
       for(std::size_t s=0;s<slots;++s)for(int f=0;f<fields;++f)if(values[s][f]!=edited[s][f])put(mpcns::bandHostIndex(s,f),values[s][f]);
     }
     mpcns::HostSnapshot from,to;
     from.bands=last;from.pages=lastPages;from.dynamics=lastDynamics;from.limiter=lastLimiter;from.extras=lastExtras;from.extras2=lastExtras2;from.adv=lastAdv;from.dynamicStereoLinks=lastDynamicLinks;from.outDelta=lastOutDelta;
     to.bands=values;to.pages=pages;to.dynamics=dynamics;to.limiter=limiter;to.extras=extras;to.extras2=extras2;to.adv=adv;to.dynamicStereoLinks=dynamicLinks;to.outDelta=outDelta;
     if(retryPart<wholeSet){
      const auto all=to;
      while(retryPart<wholeSet&&!mpcns::HostControlChanges::keepPart(from,to,retryPart)){to=all;++retryPart;}
     }
     const bool retrying=retryPart<wholeSet;
     const auto changes=mpcns::HostControlChanges::differences(from,to);
     std::vector<int> changed;for(const auto& c:changes)changed.push_back(c.index);
     const auto editTime=mpcns::EditGestures::Clock::now();
     std::vector<int> mine;for(const int i:changed)if(isEdit(i,editTime))mine.push_back(i);
     const bool step=!mine.empty();
     const auto group=[&]{return step?gestures.group(mine,editTime):0;};
     const bool room=manager_->acceptsPaddedEdit();
     const auto build=[&](Config& c,const mpcns::HostSnapshot& h){
      mpcns::applyStructural(c.advanced,mpcns::structuralFrom(h.adv));c.output.delta=h.outDelta>=.5f;
      return applyValues(c,h.bands,&last)&&synthyboy::mpc::applyPageHost(c,h.pages,&lastPages)&&applyDynamicAll(c,h.dynamics,h.extras,h.extras2,h.dynamicStereoLinks)&&synthyboy::mpc::applyLimiterHost(c,h.limiter)&&
       mpcns::applyAdvLive(c,h.adv)&&mpcns::applyAutoGain(c,h.adv,currentFs(),measuredDb);
     };
     auto next=manager_->state();
     // An edit and automation that arrive together are one change for the engine; only the edit belongs to the step.
     std::optional<Config> moved;
     if(step&&mine.size()<changed.size()){moved=manager_->state();if(!build(*moved,mpcns::HostControlChanges::without(from,to,mine)))moved.reset();}
     const bool automation=!step&&std::all_of(changed.begin(),changed.end(),ofAnyBand);
     const auto present=manager_->state();
     if(!step&&!automation&&!unclaimed)unclaimed=Unclaimed{manager_->state(),{},editTime};
     if(build(next,to)&&room&&manager_->commitLivePadded(next,retrying?retryGroup:group(),step,moved?&*moved:nullptr)){
      if(retrying)++retryPart;else gestures.accepted(mine,editTime);
      if(step&&std::chrono::steady_clock::now().time_since_epoch().count()-restoredAt_.load(std::memory_order_acquire)>std::chrono::steady_clock::duration(std::chrono::seconds{2}).count())
       restoredProgram_.store(-1,std::memory_order_release);   // an edit of the user: the program can be selected again
      if(moved)manager_->carryAB(present,*moved);
      if(step){if(unclaimed)manager_->carryAB(unclaimed->before,present);unclaimed.reset();}
      else if(!automation)unclaimed->changed.insert(unclaimed->changed.end(),changed.begin(),changed.end());
      else{
       manager_->carryAB(present,manager_->state());
       if(unclaimed)synthyboy::plugin::StepFields::restore(unclaimed->before,manager_->state(),present);
      }
      for(const int i:changed)ownWrites_.clear(i);
      acceptedSince=true;
      if(editRefused&&refusedPart<wholeSet){auto part=to;if(mpcns::HostControlChanges::keepPart(from,part,refusedPart))editRefused=false;}
      last=to.bands;lastPages=to.pages;lastDynamics=to.dynamics;lastLimiter=to.limiter;lastExtras=to.extras;lastExtras2=to.extras2;lastAdv=to.adv;lastDynamicLinks=to.dynamicStereoLinks;lastOutDelta=to.outDelta;curveDirty=true;reassert=true;advDisplayDirty=true;
     }else if(room&&!retrying&&mpcns::HostControlChanges::changedParts(from,to)>1){
      retryPart=0;retryGroup=group();gestures.accepted(mine,editTime);
     }else if(room){
      refusedAt=editTime;acceptedSince=false;
      for(refusedPart=0;refusedPart<wholeSet;++refusedPart){auto part=to;if(mpcns::HostControlChanges::keepPart(from,part,refusedPart))break;}
      if(retrying)++retryPart;
      SBEQ_LOG(Error,"host edit refused as invalid: %zu parameters taken back, first index %d",changes.size(),changes.empty()?-1:changes.front().index);
      for(const auto& c:changes){if(getNormalised(c.index)==c.requested)put(c.index,c.accepted);ownWrites_.clear(c.index);}
      editRefused=true;advDisplayDirty=true;displayUpdatePending=true;
      synthyboy::mpc::FileHostBridge::instance().showToast("SynthyBoyEQ","Host edit refused");
     }
    }else retryPart=wholeSet;
    // Structural settings (FIR taps, spectral FFT, character, oversampling) and a limiter with another delay: a rebuilt manager with
    // the exact latency budget is handed over while the transport is stopped. adv_state shows Pending until then.
    const auto topology=limiterTopology();
    if(topology!=shownTopology){shownTopology=topology;topologySince=std::chrono::steady_clock::now();refusedTopology.reset();advDisplayDirty=true;}
    const bool structural=request!=mpcns::structuralOf(manager_->running().advanced)&&!(rejected&&*rejected==request);
    const bool relatency=manager_->latencyPending()&&!(refusedTopology&&*refusedTopology==topology);
    const bool rested=!manager_->latencyPending()||std::chrono::steady_clock::now()-topologySince>=std::chrono::milliseconds(300);
    if(!swapInFlight&&stopped_.load(std::memory_order_acquire)&&(structural||relatency)&&rested&&hostSettled()){
     auto candidate=manager_->snapshot();
     mpcns::applyStructural(candidate.advanced,structural?request:mpcns::structuralOf(manager_->running().advanced));
     const double curFs=currentFs();
     bool ok=applyDynamicAll(candidate,lastDynamics,lastExtras,lastExtras2,lastDynamicLinks)&&mpcns::applyAdvLive(candidate,lastAdv)&&mpcns::applyAutoGain(candidate,lastAdv,curFs,measuredDb);
     if(ok)candidate.output.delta=lastOutDelta>=.5f;
     if(ok)try{
      auto built=std::make_unique<Manager>(curFs,candidate,mpcns::latencyBudget(curFs,candidate));
      built->configureAnalyzerStopped(analyzer_.configure(curFs));keepAnalyzing(*built);
      manager_->handOver(*built);
      next_=std::move(built);
      if(swap_.offer(next_.get()))swapInFlight=true;else{next_.reset();ok=false;}
     }catch(...){ok=false;SBEQ_LOG(Error,"exception caught while building the structural replacement manager");}
     if(!ok){if(structural)rejected=request;else refusedTopology=topology;advDisplayDirty=true;synthyboy::mpc::FileHostBridge::instance().showToast("SynthyBoyEQ",structural?"Settings rejected":"Limiter settings rejected");}
    }
   }
   if(editRefused&&acceptedSince&&mpcns::EditGestures::Clock::now()-refusedAt>=std::chrono::seconds{1}){editRefused=false;advDisplayDirty=true;}
   // Do not publish edits against the manager being retired.
   const bool canEdit=!replay&&!swapInFlight;
   if(canEdit){if(advDisplayDirty){refreshAdvDisplay();advDisplayDirty=false;}runActions();runViewActions();publishAliasWrites();}
   hostEdits_.closeIdle(mpcns::HostEdits::Clock::now(),[this](auto call,int i){sendEdit(call,i);});
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   if(overlay_&&canEdit){
    auto& queue=overlay_->graphEdits;
    synthyboy::mpc::GraphEdit edit;
    // Keep an unaccepted edit until the DSP queue has space; don't discard
    // motion increments or block the overlay/audio threads.
    if(!pendingGraph)for(unsigned i=0;i<128&&queue.pop(edit,&pendingStroke);++i){
     if(edit.generation!=queue.generation())continue;
     if(edit.action==mpcns::GraphAction::ClearMeters){analyzer_.displayTelemetry().clearMaxima();continue;}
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
     queue.absorbInto(*pendingGraph);
     if(pendingGraph->generation!=queue.generation())pendingGraph.reset();
     else if(std::chrono::steady_clock::now()-pendingGraphSince>std::chrono::milliseconds(500)){
      // An unavailable DSP/host must not replay old touch motion after resuming.
      queue.invalidate();pendingGraph.reset();
     }
     else if(pendingGraph->action==synthyboy::mpc::GraphAction::SketchApply){
      if(hostSettled()){applySketch(*pendingGraph);pendingGraph.reset();}
     }
     else if(hostSettled()){
      bool grabQ=false;
      if(pendingGraph->action==synthyboy::mpc::GraphAction::GrabPeak){
       if(const auto peak=analyzer_.findPeakNear(pendingGraph->a,0.35,-80.)){
        pendingGraph->action=synthyboy::mpc::GraphAction::Add;
        pendingGraph->a=peak->frequencyHz;
        pendingGraph->b=0.;
        grabQ=true;
       }else{pendingGraph.reset();continue;}
      }
      auto staged=currentBank();auto& encoded=staged.bands;auto& dynamic=staged.dynamics;
      // The edit follows its band by the persistent id; a band that is gone drops the edit.
      const auto& state=manager_->state();
      const auto target=synthyboy::mpc::resolveGraphEdit(*pendingGraph,state.bands);
      if(target)pendingGraph=target;
      const bool move=pendingGraph->action==mpcns::GraphAction::Move||pendingGraph->action==mpcns::GraphAction::MoveTo||pendingGraph->action==mpcns::GraphAction::MoveThreshold;
      const bool group=target&&move&&isMulti()&&selection.contains(target->slot)&&selection.bits().count()>1;
      const auto member=[&](std::size_t s){return selection.contains(s);};
      const auto scale=group?readView(0).scaleMask:std::uint16_t(0);
      if(group)pendingGraph=mpcns::limitGroupEdit(*pendingGraph,member,last,lastDynamics,state.bands,state.staticGainScale,scale);
      const auto* applied=target&&target->action!=mpcns::GraphAction::Add?&*state.bands[target->slot]:nullptr;
      const auto slot=target?mpcns::stageGraphEdit(*pendingGraph,encoded,dynamic,&staged,applied,state.staticGainScale):std::optional<std::size_t>{};
      if(!slot)pendingGraph.reset();
      else{
       if(grabQ)if(const auto qn=synthyboy::plugin::ParameterRegistry::toNormalized(synthyboy::plugin::BandParameter::Q,4.0))encoded[*slot][std::size_t(synthyboy::plugin::BandParameter::Q)]=float(*qn);
       if(group)mpcns::stageGroupMove(*pendingGraph,member,last,state.bands,state.staticGainScale,scale,encoded,dynamic);
       const auto from=selectedId();
       auto next=manager_->state();
       // The extras (slope, detector ...) belong to the band: a moved band takes them along, a reset or new band starts from the factory.
       auto& extras=staged.extras;auto& extras2=staged.extras2;auto& dynamicLinks=staged.dynamicStereoLinks;
       if(pendingGraph->action==synthyboy::mpc::GraphAction::MoveSlot){std::swap(extras[pendingGraph->slot],extras[*slot]);std::swap(extras2[pendingGraph->slot],extras2[*slot]);std::swap(dynamicLinks[pendingGraph->slot],dynamicLinks[*slot]);}
       else if(pendingGraph->action==synthyboy::mpc::GraphAction::Add||pendingGraph->action==synthyboy::mpc::GraphAction::Reset){extras[*slot]=synthyboy::mpc::factoryExtras();extras2[*slot]=synthyboy::mpc::factoryExtras2();dynamicLinks[*slot]=1.f;}
       if((pendingGraph->action==mpcns::GraphAction::Add||pendingGraph->action==mpcns::GraphAction::Reset)&&next.bands[*slot])next.bands[*slot]->id=0;
       const bool changed=mpcns::graphIdentityChange(pendingGraph->action)||encoded!=last||dynamic!=lastDynamics||extras!=lastExtras||extras2!=lastExtras2||dynamicLinks!=lastDynamicLinks;
       const auto commitGraph=[&]{
        if(!applyValues(next,encoded,&last)||!applyDynamicAll(next,dynamic,extras,extras2,dynamicLinks)||!mpcns::applyAutoGain(next,lastAdv,currentFs(),measuredDb))return false;
        mpcns::carryMovedIds(next.bands,manager_->state().bands,*pendingGraph,*slot);
        return hostSettled()&&pendingGraph->generation==queue.generation()&&manager_->commitLivePadded(next,pendingGraph->historyGroup);
       };
       if(!changed||commitGraph()){
        if(changed){editRefused=false;advDisplayDirty=true;}
        // Stable parameter IDs and selected aliases share the same SDK path
        // as native controls. Recheck each field just before publication to
        // preserve concurrent host writes that are already visible.
        const auto publishGraphValue=[&](int index,float previous,float value){
         if(previous!=value&&getNormalised(index)==previous){setNormalised(index,value);reportEdit(index);}
        };
        for(std::size_t s=0;s<slots;++s){
         for(int f=0;f<fields;++f)publishGraphValue(mpcns::bandHostIndex(s,f),last[s][f],encoded[s][f]);
         for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)publishGraphValue(mpcns::dynamicHostIndex(s,f),lastDynamics[s][f],dynamic[s][f]);
         for(std::size_t f=0;f<mpcns::extraFieldCount;++f)publishGraphValue(mpcns::extraHostIndex(s,f),lastExtras[s][f],extras[s][f]);
         for(int f=0;f<mpcns::SlotCount;++f)publishGraphValue(mpcns::slotHostIndex(s,mpcns::SlotIndex(f)),lastExtras2[s][f],extras2[s][f]);
         publishGraphValue(mpcns::dynamicStereoLinkIndex(s),lastDynamicLinks[s],dynamicLinks[s]);
        }
        if(changed){
         last=encoded;lastDynamics=dynamic;lastExtras=extras;lastExtras2=extras2;lastDynamicLinks=dynamicLinks;reassert=true;
         for(std::size_t f=0;f<synthyboy::mpc::dynamicFieldCount;++f)lastPages[f]=dynamic[0][f];
         curveDirty=true;
        }
        if(pendingGraph->action==synthyboy::mpc::GraphAction::Add)newBands.added(manager_->state().bands,*slot,from);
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
   // A capture lasts while its button is on. Commands are one-shot and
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
    const auto& result=match.result();
    if(!result||match.capturing())match.applied(false);
    else{
     const auto bank=currentBank();
     if(result->bands.size()>mpcns::hostVacancies(bank))match.noCapacity();
     else if(const auto staged=mpcns::hostSketchBank(bank,result->bands,manager_->state().staticGainScale)){
      auto next=manager_->state();
      bool ok=applyValues(next,staged->bank.bands,&last);
      if(ok){
       for(std::size_t s=0;s<slots;++s)if(auto& b=next.bands[s];b&&(staged->slots>>s&1u))b->id=0;
       ok=applyDynamicAll(next,staged->bank.dynamics,staged->bank.extras,staged->bank.extras2,staged->bank.dynamicStereoLinks)&&
          mpcns::applyAutoGain(next,lastAdv,currentFs(),measuredDb)&&
          hostSettled()&&!cancelMatch()&&manager_->commitLivePadded(next);
      }
      if(ok){
       const auto publishMatch=[&](int index,float previous,float value){
        if(previous!=value){setNormalised(index,value);plainWrites_.mark(index);}
       };
       for(std::size_t s=0;s<slots;++s){
        for(int f=0;f<fields;++f)publishMatch(mpcns::bandHostIndex(s,f),last[s][f],staged->bank.bands[s][f]);
        for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)publishMatch(mpcns::dynamicHostIndex(s,f),lastDynamics[s][f],staged->bank.dynamics[s][f]);
        for(std::size_t f=0;f<mpcns::extraFieldCount;++f)publishMatch(mpcns::extraHostIndex(s,f),lastExtras[s][f],staged->bank.extras[s][f]);
        for(int f=0;f<mpcns::SlotCount;++f)publishMatch(mpcns::slotHostIndex(s,mpcns::SlotIndex(f)),lastExtras2[s][f],staged->bank.extras2[s][f]);
        publishMatch(mpcns::dynamicStereoLinkIndex(s),lastDynamicLinks[s],staged->bank.dynamicStereoLinks[s]);
       }
       invalidateBank();
       editRefused=false;advDisplayDirty=true;reassert=true;
       last=staged->bank.bands;lastDynamics=staged->bank.dynamics;lastExtras=staged->bank.extras;lastExtras2=staged->bank.extras2;lastDynamicLinks=staged->bank.dynamicStereoLinks;
       for(std::size_t f=0;f<mpcns::dynamicFieldCount;++f)lastPages[f]=staged->bank.dynamics[0][f];
       refreshProxies();match.applied(true);curveDirty=true;
      }else match.applied(false);
     }else match.applied(false);
    }
   }
   unsigned matchSignature=unsigned(match.status())+unsigned(match.sourceFrames())*31u+unsigned(match.referenceFrames())*997u;
   auto& display=analyzer_.displayTelemetry();
   synthyboy::plugin::EQTelemetry telemetry{};
   bool received=false;
   for(unsigned i=0;i<32&&manager_->pollTelemetry(telemetry);++i){if(received)latestTelemetry.follow(telemetry);else latestTelemetry=telemetry;received=true;}
   // Graph view: a changed zoom window needs resampled curves; the other settings are carried in the frame as they are.
   auto viewNow=readView(selMask);
   {
    mpcns::GraphRange::Touch touch;touch.playing=playing_.load(std::memory_order_acquire);
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
    touch.graph=overlay_->finger.onGraph();touch.dial=overlay_->finger.onDial();
#endif
    const double reach=display.reachDb();
    graphRange.update(viewNow.rangeDb,reach,touch,std::chrono::steady_clock::now());
    if(fitGraph){fitGraph=false;graphRange.fit(reach);}
    viewNow.rangeDb=display.view.rangeDb;
    if(const auto at=std::chrono::steady_clock::now();at-lastRangeStep>=editPicture){lastRangeStep=at;viewNow.rangeDb=graphRange.step();}
   }
   if(viewNow.sketch)viewNow.freeBands=unsigned(mpcns::hostVacancies(currentBank()));
   if(!(display.view==viewNow)){
    if(display.view.zoom!=viewNow.zoom||display.view.pan!=viewNow.pan)curveDirty=true;
    display.view=viewNow;++display.revision;edited=true;
   }
   const auto slot=selectedSlot();
   const auto now=std::chrono::steady_clock::now();
   if(received||display.dynamicSlot!=slot||curveDirty){display.read(latestTelemetry,manager_->running(),slot,std::chrono::duration<double>(now-lastRead).count());lastRead=now;}
   // A new playback starts with fresh maxima, as a tap on the meters does.
   const bool playing=!stopped_.load(std::memory_order_acquire);
   if(playing&&!wasPlaying)display.clearMaxima();
   wasPlaying=playing;
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
   const auto graphGeneration=overlay_->graphEdits.generation();
   if(display.graphGeneration!=graphGeneration){display.graphGeneration=graphGeneration;++display.revision;edited=true;}
#endif
   const bool matchChanged=matchSignature!=lastMatchSignature;lastMatchSignature=matchSignature;
   const float mode=getNormalised(analyzerModeIndex);
   if(mode!=lastMode||settingsChanged||matchChanged||curveDirty)edited=true;
   lastMode=mode;
   if(before!=analyzer_.frame()||wasReady!=analyzer_.ready()||edited||display.revision!=lastDisplayRevision)pictureWaiting=true;
   dynamicsMoved|=received;
   // Curves and frames are made at the pace of the display, not at that of the audio or of this loop.
   if(pictureWaiting&&now-lastPicture>=(edited?editPicture:soundPicture)){
    const auto* bank=manager_->phaseBank();
    if(curveDirty||!curves->current(bank))display.sampleEQ(manager_->running(),currentFs(),&latestTelemetry,&viewNow,bank,curves.get());
    else if(dynamicsMoved)display.followDynamics(latestTelemetry,*curves);
    publishAnalyzer();
    lastDisplayRevision=display.revision;lastPicture=now;curveDirty=dynamicsMoved=edited=pictureWaiting=false;
   }
   if(displayUpdatePending&&!stop_.load(std::memory_order_acquire)){displayUpdatePending=false;requestDisplayUpdate();}
   std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
 }
public:
 // Marks the calling thread while it restores a saved state: the aliases written there are not user edits.
 struct StateLoad{
  const SynthyBoyEQ* previous=loading_;
  explicit StateLoad(SynthyBoyEQ* p)noexcept{loading_=p;}
  ~StateLoad(){loading_=previous;}
 };
 // The control worker sees a stored state in whole: half of one can be invalid, and its refusal would take loaded values back.
 // In a running instance the load is one Undo step, like a program, also during playback.
 template<class Load> VstIntPtr loadChunk(Load&& apply){
  namespace m=synthyboy::mpc;
  std::lock_guard<std::mutex> lock(programMutex_);
  const StateLoad mark(this);
  const auto now=[this]{return m::HostControlChanges::Reader([this](int i){return getNormalised(i);}).snapshot();};
  const auto before=now();
  // The host reads all values of a new instance, but its dials and lamps follow a load into a running one only when they are told.
  const auto values=[this]{std::vector<float> v;for(int i=0;i<numParams();++i)v.push_back(getNormalised(i));return v;};
  const bool running=builtSr_.load(std::memory_order_acquire)!=0;
  const auto shown=running?values():std::vector<float>{};
  const auto result=apply();
  loaded_=true;
  if(running){const auto loaded=values();for(std::size_t i=0;i<loaded.size();++i)if(loaded[i]!=shown[i])plainWrites_.mark(int(i));}
  for(const auto& change:m::HostControlChanges::differences(before,now()))ownWrites_.mark(change.index);
  return result;
 }
 int program()const noexcept{return program_.load(std::memory_order_acquire);}
 // One Undo step, and no automation. Bypass and the output monitor stay as they are: they are ways to listen, not part of a sound.
 // So do Linear Quality and Oversampling: how much delay and load to spend is the user's choice, and no program has a stage that uses them.
 void loadProgram(int n){
  namespace m=synthyboy::mpc;
  if(n<0||n>=int(m::programCount()))return;
  program_.store(n,std::memory_order_release);
  if(restoredProgram_.exchange(-1,std::memory_order_acq_rel)==n)return;
  const m::HostControlChanges::Reader factory([this](int i){return param(i).toNormalised(param(i).def);});
  auto wanted=m::programSnapshot(m::factoryPrograms()[std::size_t(n)],factory.snapshot());
  std::lock_guard<std::mutex> lock(programMutex_);
  const m::HostControlChanges::Reader present([this](int i){return getNormalised(i);});
  for(std::size_t f=0;f<m::pageHostCount;++f)if(m::pageHostFields[f].key=="bypass")wanted.pages[f]=present.snapshot().pages[f];
  for(const auto field:{m::StereoMonitor,m::PhaseQuality,m::OutOversampling})wanted.adv[field]=present.snapshot().adv[field];
  // The dials and lamps of the page follow a program only when the host is told every value.
  if(const int link=m::advIndex(m::StereoLink);getNormalised(link)!=0.f){setNormalised(link,0.f);plainWrites_.mark(link);}
  for(const auto& change:m::HostControlChanges::differences(present.snapshot(),wanted)){ownWrites_.mark(change.index);setNormalised(change.index,change.requested);plainWrites_.mark(change.index);}
 }
 void saveExtraState(std::vector<std::uint8_t>& out)override{
  const std::string_view name=synthyboy::mpc::factoryPrograms()[std::size_t(program())].name;out.assign(name.begin(),name.end());
 }
 void loadExtraState(const std::uint8_t* data,std::size_t size)override{
  const int n=synthyboy::mpc::programByName({reinterpret_cast<const char*>(data),size});
  if(n<0)return;
  program_.store(n,std::memory_order_release);restoredAt_.store(std::chrono::steady_clock::now().time_since_epoch().count(),std::memory_order_release);
  restoredProgram_.store(n,std::memory_order_release);
 }
 static mpc::Param toParam(const synthyboy::mpc::HostParam& h){
  using K=synthyboy::mpc::HostParam::Kind;
  mpc::Param out;
  switch(h.kind){
   case K::Int:out=mpc::intParam(h.id.c_str(),h.label.c_str(),int(h.min),int(h.max),int(h.def),h.unit.c_str());break;
   case K::Bool:out=mpc::boolParam(h.id.c_str(),h.label.c_str(),h.def>=.5f);break;
   case K::Choice:out=mpc::choiceParam(h.id.c_str(),h.label.c_str(),h.choices,int(h.def));break;
   case K::Float:
    if(h.curve==(char)103)out=mpc::logParam(h.id.c_str(),h.label.c_str(),h.min,h.max,h.def,h.unit.c_str(),h.decimals);
    else out=mpc::floatParam(h.id.c_str(),h.label.c_str(),h.min,h.max,h.def,h.unit.c_str(),h.decimals);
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
   for(const auto& p:synthyboy::mpc::factoryPrograms())addProgram(p.name,{});   // the names; loadProgram writes the values
   const int oldPictures=synthyboy::mpc::imagecache::sweepOnce();(void)oldPictures;
#if SYNTHYBOYEQ_DEV_LOG
   std::uint64_t hash=1469598103934665603ull;   // FNV-1a over the ordered parameter ids: a changed table (host ABI) shows as another hash
   for(const auto& h:table){for(const char c:h.id){hash^=std::uint8_t(c);hash*=1099511628211ull;}hash^=0xff;hash*=1099511628211ull;}
   if(oldPictures>=0)SBEQ_LOG(Info,"host picture cache: %d files of an earlier run removed",oldPictures);
   SBEQ_LOG(Info,"plugin constructed this=%p params=%zu table_hash=%016llx initial_latency=%d",static_cast<const void*>(this),table.size(),(unsigned long long)hash,info().latencySamples);
#endif
  }
#ifdef SYNTHYBOYEQ_MPCKIT_OVERLAY
  overlay_->hostBridge=&synthyboy::mpc::FileHostBridge::instance();
  overlay_->hostBridge->pollState();
  overlaySlot_=synthyboy::mpc::attachAnalyzer(*overlay_);
  if(overlaySlot_<0){SBEQ_LOG(Error,"overlay attach returned %d (negative = no free overlay plane, unverified against the kit)",overlaySlot_);overlay_->hostBridge->showToast("SynthyBoyEQ Display","No free overlay plane");}else SBEQ_LOG(Info,"overlay attached slot=%d",overlaySlot_);
  setNormalised(overlayIndex,synthyboy_mpc::overlay::instanceParamValue(overlaySlot_));
#endif
  rebuildThread_=std::thread([this]{rebuildLoop();});
 }
 int qLinkTarget(int knob)const noexcept{return synthyboy::mpc::QLinks::target(knob,[this](int i){return getNormalised(i);});}
 // Title and unit of a Q-Link are those of its control, empty while it has none. Null for every other parameter.
 const char* qLinkText(int index,bool unit)const noexcept{
  const int knob=qLinkOf(index);if(knob<0)return nullptr;
  const int target=qLinkTarget(knob);
  if(target<0)return "";
  return unit?param(target).unit.c_str():synthyboy::mpc::qLinkTitle(param(target).name).data();
 }
 // Normalized fields show the physical value or the choice, every other number its declared unit (HostValueText.h). Declared choices and flags keep the SDK text.
 bool formatValue(int index,float plainValue,std::string& out) override {
  if(index<0||index>=numParams()){SBEQ_COUNT(FormatFailures);SBEQ_RT("formatValue unexpected index",index,0);return false;}   // no table is built per call
  if(const int knob=qLinkOf(index);knob>=0){
   const int target=qLinkTarget(knob);
   out=target<0?std::string{}:displayText(target);
   return true;
  }
  const double fs=currentFs();
  if(synthyboy::mpc::hostValueText(index,plainValue,fs>0?fs:48000.,out))return true;
  const auto& p=param(index);
  return p.kind!=mpc::Param::Kind::Choice&&p.kind!=mpc::Param::Kind::Bool&&synthyboy::mpc::unitValueText(plainValue,p.unit,p.decimals,p.min<0,out);
 }
 void parameterChanged(int index,float value) override {
  SBEQ_COUNT(ParamChanges);
  if(const int knob=qLinkOf(index);knob>=0){
   if(loading_==this)qLinks_.forget(knob);   // a stored value means nothing: the control thread tells the host the present one
   else if(refreshing_!=this)turnQLink(knob,value);
   return;
  }
  if(index>=synthyboy::mpc::viewHostTotal&&index<synthyboy::mpc::pageViewBase){
   if(refreshing_!=this&&loading_!=this)listKey(index,value);
   return;
  }
  controlChanges_.mark(index);
  if(const auto button=momentaryButton(index);button<std::size(momentaryButtons))presses_.write(button,getNormalised(index)>=.5f);
  if(index>=matchBase&&index<matchBase+9){
   const unsigned pulse=matchPulseMask&(1u<<(index-matchBase));
   if(pulse){
    if(getNormalised(index)>=.5f)matchPulses_.fetch_or(pulse,std::memory_order_release);
    return;
   }
  }
  if(refreshing_==this)return;
  if(index==selectionIndex){refreshProxies();return;}
  if(index>=proxyBase&&index<proxyBase+fields){
   writeFromAlias(bandControlIndex(selectedSlot(),index-proxyBase),index);
  }else if(index>=synthyboy::mpc::dynamicProxyBase&&index<synthyboy::mpc::dynamicProxyBase+int(synthyboy::mpc::dynamicFieldCount)){
   writeFromAlias(synthyboy::mpc::dynamicHostIndex(selectedSlot(),index-synthyboy::mpc::dynamicProxyBase),index);
  }else if(index>=synthyboy::mpc::extraProxyBase&&index<synthyboy::mpc::extraProxyBase+int(synthyboy::mpc::extraFieldCount)){
   writeFromAlias(synthyboy::mpc::extraHostIndex(selectedSlot(),std::size_t(index-synthyboy::mpc::extraProxyBase)),index);
  }else if(index>=synthyboy::mpc::advProxyBase&&index<synthyboy::mpc::advProxyBase+int(synthyboy::mpc::SlotCount)){
   writeFromAlias(synthyboy::mpc::slotHostIndex(selectedSlot(),synthyboy::mpc::SlotIndex(index-synthyboy::mpc::advProxyBase)),index);
  }else if(index==synthyboy::mpc::dynamicStereoLinkProxyIndex){
   writeFromAlias(synthyboy::mpc::dynamicStereoLinkIndex(selectedSlot()),index);
  }else if(ofSelectedBand(index))refreshProxies();
 }
 ~SynthyBoyEQ()override{
  SBEQ_LOG(Info,"plugin destroyed this=%p",static_cast<const void*>(this));
  gate_.hold();
  rebuildStop_.store(true,std::memory_order_release);
  joinRebuild();
  (void)gate_.begin();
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
   if(rebuildStop_.load(std::memory_order_acquire)||rebuildRequested_.load(std::memory_order_acquire))gate_.hold();
   else gate_.end();
  }
 }
 void doPrepare(double sr,int block){
  synthyboy::mpc::RebuildScope scope(gate_);   // process() outputs silence from here to the end; waits for a block in flight
  if(!scope.ok()){SBEQ_LOG(Error,"prepare: process() did not leave within 2 s, rebuild abandoned (nothing was freed)");return;}
  builtSr_.store(0,std::memory_order_release);builtBlock_.store(0,std::memory_order_release);
  SBEQ_LOG(Info,"prepare step: stopWorker");stopWorker();
  SBEQ_LOG(Info,"prepare step: swap uninstall");swap_.install(nullptr);
  const auto past=std::move(manager_);   // its Undo history and A/B store go on in the next manager
  SBEQ_LOG(Info,"prepare step: manager set aside");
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
   ownWrites_.take([](int){});   // the new engine starts from these values
   const auto values=readHost();
   namespace mpcns=synthyboy::mpc;
   const auto pages=readPages();
   const auto dynamics=readDynamics();
   const auto extras=readExtras();
   const auto extras2=readExtras2();
   const auto limiter=readLimiter();
   const auto adv=readAdv();
   const auto dynamicLinks=readDynamicStereoLinks();
   const double measuredDb=mpcns::advPlain(mpcns::OutAutoGainDb,adv[mpcns::OutAutoGainDb]);   // the measured value survives a project reload in its display parameter
   // The requested structural settings (phase mode, FIR taps, spectral FFT, character, oversampling) are applied here; a request the engine
   // cannot realise falls back to zero latency and shows as Rejected.
   const auto build=[&](const mpcns::Structural& request)->std::unique_ptr<Manager>{
    Config initial;
    if(!applyValues(initial,values)||!mpcns::applyPageHost(initial,pages)||!mpcns::applyDynamicHost(initial,dynamics))return {};
    mpcns::applyStructural(initial.advanced,request);
    if(!mpcns::applyExtraHost2(initial,extras,extras2)||!mpcns::applyLimiterHost(initial,limiter)||!mpcns::applyAdvLive(initial,adv)||!mpcns::applyAutoGain(initial,adv,sr,measuredDb))return {};
    mpcns::applyDynamicStereoLinks(initial,dynamicLinks);
    try{return std::make_unique<Manager>(sr,initial,mpcns::latencyBudget(sr,initial));}catch(...){SBEQ_LOG(Error,"exception caught while constructing the Manager");return {};}
   };
   const auto request=mpcns::structuralFrom(adv);
   std::optional<mpcns::Structural> rejected;
   manager_=build(request);
   if(!manager_&&!(request==mpcns::Structural{})){rejected=request;manager_=build(mpcns::Structural{});SBEQ_LOG(Warn,"structural request rejected, fell back to zero latency");}
   if(!manager_){SBEQ_LOG(Error,"prepare: no manager could be built, plugin passes silence");return;}
   if(past)past->handOver(*manager_);
   manager_->configureAnalyzerStopped(analyzer_.configure(sr));keepAnalyzing(*manager_);
   measure_=std::make_unique<mpcns::AutoGainMeasure>(sr);
   analyzer_.packetTap([this](const synthyboy::plugin::AnalyzerPacket& p){if(measure_)measure_->consume(p);});
   swap_.install(manager_.get());
   reportLatency(static_cast<int>(manager_->latency()));   // only when it differs from the value already announced (constructor), never from the audio thread (prepare defers)
   SBEQ_LOG(Info,"prepared latency=%d announced=%d",static_cast<int>(manager_->latency()),info().latencySamples);
   if(!past)abSlot_=unsigned(std::lround(getNormalised(mpcns::actionHostBase+mpcns::ActAbSlot)));   // else the slot goes on with the history
   stop_.store(false,std::memory_order_release);worker_=std::thread([this,values,pages,dynamics,limiter,extras,extras2,adv,dynamicLinks,rejected,measuredDb]{run(values,pages,dynamics,limiter,extras,extras2,adv,dynamicLinks,rejected,measuredDb);});
   // Only publish success once worker construction has succeeded.
   builtSr_.store(sr,std::memory_order_release);builtBlock_.store(io_.capacity(),std::memory_order_release);
  }catch(...){SBEQ_LOG(Error,"exception caught in prepare");stopWorker();swap_.install(nullptr);manager_.reset();}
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
  playing_.store(ctx.transport.valid&&ctx.transport.playing,std::memory_order_release);
  // A rebuilt manager takes over in the block after the one that faded out.
  const bool leaving=stopped&&!fade_.down()&&swap_.pending();
  auto* const before=swap_.active();
  Manager* manager=leaving?before:swap_.acquire(stopped);
  if(manager!=before&&manager)fade_.wait(manager->latency());
  if(manager&&resetPhase_.load(std::memory_order_acquire)==ResetPhase::Quiescent){
   manager->resetAudioQuiescent();
   resetPhase_.store(ResetPhase::Idle,std::memory_order_release);
  }
  bool rendered=false;
  if(manager){
   synthyboy::mpc::FlushDenormalsScope denormals;
   rendered=renderAudioBlock(io_,*manager,ctx);
  }
  if(rendered){
   if(leaving)fade_.out(ctx.outputs,ctx.numOutputs,ctx.numFrames);else fade_.in(ctx.outputs,ctx.numOutputs,ctx.numFrames);
   return;
  }
  if(leaving)fade_.wait(0);   // nothing to fade: the rebuilt manager takes over in the next block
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
  std::vector<std::uint8_t> cleaned;
  const auto* bytes=static_cast<const std::uint8_t*>(ptr);
  constexpr std::string_view transient[]={
   "act_undo","act_redo","act_ab_copy","act_band_add","act_band_delete",
   "act_band_duplicate","act_band_split","selected_solo","sidechain_listen","spectral_delta","out_delta",
   "out_autoGainCapture","act_zoom_in","act_zoom_out","act_chip_prev",
   "act_chip_next","act_view_fit","view_sketch","match_capture_source",
   "match_capture_reference","match_generate","match_apply","match_clear"
  };
  const auto mark=[&](std::string_view id,const std::uint8_t* values,std::size_t length){
   if((std::find(std::begin(transient),std::end(transient),id)==std::end(transient)&&id.rfind("view_list_",0)!=0)||
      std::all_of(values,values+length,[](auto byte){return byte==0;}))return;
   // These boolean actions are UI events. The SDK calls parameterChanged
   // while parsing, before audio can trigger the state reset handshake.
   if(cleaned.empty())cleaned.assign(bytes,bytes+value);
   std::fill_n(cleaned.begin()+(values-bytes),length,0);
  };
  try{
   if(value<=0||!validSdkChunk(ptr,std::size_t(value),mark))return 0;
  }catch(const std::bad_alloc&){return 0;}
  return static_cast<SynthyBoyEQ*>(plugin)->loadChunk([&]{return mpc::detail::dispatcher(effect,opcode,index,value,cleaned.empty()?ptr:cleaned.data(),opt);});
 }
 auto* const eq=static_cast<SynthyBoyEQ*>(static_cast<mpc::Plugin*>(effect->object));
 if(opcode==effSetProgram){eq->loadProgram(int(value));return 0;}
 if(opcode==effGetProgram)return eq->program();
 if(opcode==effGetProgramName&&ptr){std::snprintf(static_cast<char*>(ptr),kVstMaxProgNameLen,"%s",eq->programName(eq->program()));return 0;}
 if((opcode==effGetParamName||opcode==effGetParamLabel)&&ptr)
  if(const char* text=static_cast<SynthyBoyEQ*>(static_cast<mpc::Plugin*>(effect->object))->qLinkText(index,opcode==effGetParamLabel)){
   std::snprintf(static_cast<char*>(ptr),32,"%s",text);return 0;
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


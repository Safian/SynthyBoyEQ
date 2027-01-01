#pragma once
#include <SDKAdapter/AnalyzerMailbox.h>
#include <SDKAdapter/DevLog.h>
#include <SDKAdapter/EditGestures.h>
#include <SDKAdapter/HostBridge.h>
#include <shell-mpc/overlay/overlay_layout.h>
#include <shell-mpc/overlay/service.h>
#include <SDKAdapter/ChoiceListSession.h>
#include <SDKAdapter/AnalyzerModes.h>
#include <SDKAdapter/LivePageViews.h>
#include <shell-mpc/overlay/scene_cpu.h>
#include <cstring>

namespace synthyboy::mpc {
namespace ov=synthyboy_mpc::overlay;
namespace gpu=ov::gpu;
// Overlay mailbox instance: no borrowed plugin pointer. If upstream detach
// times out, retaining this object cannot expose a destroyed DSP or SDK instance.
class AnalyzerOverlayInstance final:public mpckit::IInstance {
 mutable AnalyzerFrame latest_{};
public:
 ChoiceListSession listSession;
 IHostBridge* hostBridge=nullptr;
 bool hostCovered()const noexcept{
  if(!hostBridge)return false;
  try{
   hostBridge->pollState();
   std::string why;
   return hostBridgeCovered(hostBridge->state(),why);
  }catch(...){return false;}
 }
 void listOpened(int k) noexcept {
  // Discard deferred graph input even when the popup opens and closes
  // between overlay updates.
  listSession.opened(k);graphEdits.invalidate();
 }
 bool nativeChoiceListOpen()const noexcept override{return listSession.open();}
 bool takeNativePopupClose() noexcept override{
  if(!listSession.takeTap())return false;
  if(hostBridge){
   try{
    hostBridge->pollState();
    const auto st=hostBridge->state();
    if(st.live&&!st.popup.empty()&&st.popup!="No Popup"&&hostBridge->closePopup(0,0))
     return false;
   }catch(...){}
  }
  return true;
 }
 void nativeScreenShown(int view) noexcept override{listSession.screenShown(view);}
 AnalyzerMailbox mailbox;
 GraphEditQueue graphEdits;
 HostFinger finger;
 const mpckit::IParamSource& params()const noexcept override {
  static const mpckit::ParamDesc dummy{};
  static const mpckit::ParamTable table(&dummy,0);
  return table;
 }
 float param(int)const noexcept override{return 0;}
 void writeParam(int,float)noexcept override{}
 double sampleRate()const noexcept override{return latest_.fs;}
 void setQGroup(const int*,int)noexcept override{}
 bool readLive(void* out,size_t bytes)const noexcept override{
  SBEQ_CALLBACK("overlay readLive");
  if(!out||bytes!=sizeof(AnalyzerFrame)||hostCovered())return false;
  const_cast<AnalyzerMailbox&>(mailbox).takeLatest(latest_);
  std::memcpy(out,&latest_,sizeof latest_);
  return latest_.valid||latest_.display.eqValid||latest_.display.meterValid||latest_.display.dynamicValid;
 }
};
class AnalyzerView final:public ov::IView {
 AnalyzerFrame frame_{},next_{};
 bool choiceListOpen_=false;
 LivePage page_;
 const char* name_;
 mpckit::Rect region_;
 int panelEdge_=1280;
 LiveGraphTouch touch_;
 GraphStroke pendingStroke_{};
 unsigned pendingStrokeCount_=0;
 double pendingStrokeSince_=0;
 double lastTouchClock_=0,startTouchClock_=0;
 bool gestureDirty_=false;
 bool acceptsGraphInput(GraphEditQueue& queue)noexcept{
  if(frame_.display.eqValid&&frame_.display.graphGeneration==queue.generation())return true;
  dropGesture();
  return false;
 }
 void submitStroke(GraphEditQueue& queue,double now)noexcept{
  if(!pendingStrokeCount_)return;
  if(now-pendingStrokeSince_>500||!frame_.display.view.sketch||
     queue.pushStroke(pendingStroke_,pendingStrokeCount_,frame_.display.graphGeneration)){
   pendingStrokeCount_=0;
   touch_.clearSketch();
   gestureDirty_=true;
  }
 }
public:
 explicit AnalyzerView(LivePage page=LivePage::Analyzer,const char* name="eq-analyzer",mpckit::Rect region={12,174,1256,380}):page_(page),name_(name),region_(region){touch_.dynamicPage=page==LivePage::Dynamic;}
 const char* name()const noexcept override{return name_;}
 void targets(std::vector<int>&)const override{}
 bool update(const ov::ViewInput& in)override{
  SBEQ_CALLBACK("overlay view update");
  ++counters_.updates;
  if(panelEdge_!=in.panelEdgeX){dropGesture();panelEdge_=in.panelEdgeX;}
  const bool listOpen=in.io&&in.io->nativeChoiceListOpen();
  const bool listChanged=listOpen!=choiceListOpen_;choiceListOpen_=listOpen;
  if(!in.live){const bool changed=valid()||listChanged;dropGesture();gestureDirty_=false;resetInPlace(frame_);return changed;}
  if(in.io&&in.io->nativeChoiceListOpen())dropGesture();
  else if(in.io&&(page_==LivePage::EQ||page_==LivePage::Dynamic)){
   auto& queue=static_cast<AnalyzerOverlayInstance&>(*in.io).graphEdits;
   if(acceptsGraphInput(queue))touch_.flush(frame_.display.graphGeneration,[&](GraphEdit e){return queue.push(e);});
  }
  SBEQ_STACK("overlay update");auto& next=next_;std::memcpy(&next,in.live,sizeof next);   // member scratch: the 420 KB frame is never a stack object
  if(touch_.menu()>=0&&std::size_t(touch_.menu())!=next.display.dynamicSlot){touch_.cancel();gestureDirty_=true;}
  // FFT data can be unavailable while a live page is already drawing.
  // Trigger on validity transitions, including clears without a new revision.
  const bool validityChanged=next.valid!=frame_.valid||next.display.eqValid!=frame_.display.eqValid||
      next.display.meterValid!=frame_.display.meterValid||next.display.dynamicValid!=frame_.display.dynamicValid||
      next.display.stereoValid!=frame_.display.stereoValid;
  const bool changed=listChanged||validityChanged||next.display.graphGeneration!=frame_.display.graphGeneration||
      next.display.revision!=frame_.display.revision||next.sequence!=frame_.sequence||next.fs!=frame_.fs||next.mode!=frame_.mode||next.matchStatus!=frame_.matchStatus||next.matchSourceFrames!=frame_.matchSourceFrames||next.matchReferenceFrames!=frame_.matchReferenceFrames||!(next.settings==frame_.settings);
  frame_=next;
  if(pendingStrokeCount_&&in.io&&!in.io->nativeChoiceListOpen()){
   auto& queue=static_cast<AnalyzerOverlayInstance&>(*in.io).graphEdits;
   if(acceptsGraphInput(queue))submitStroke(queue,in.nowMs);
  }
  const bool redraw=changed||gestureDirty_;
  gestureDirty_=false;if(redraw)++counters_.changes;return redraw;
 }
 bool valid()const noexcept override{return !choiceListOpen_&&(page_==LivePage::Analyzer?frame_.valid:(frame_.display.eqValid||frame_.display.meterValid||frame_.display.dynamicValid));}
 bool describe(gpu::SceneBuilder& scene,int index,int w,int h)const override{
  SBEQ_CALLBACK("overlay view describe");
  if(w<80||h<80)return false;
  scene.begin(gpu::kKindUi,index,w,h);
  scene.clear(studio::canvas);
  if(page_!=LivePage::Analyzer){
   if(!emitLivePage(scene,page_,frame_,w,h,gpu::kMaxCurve))return false;
   if((page_==LivePage::EQ||page_==LivePage::Dynamic)&&touch_.sketchPoints()>1){
    for(unsigned i=1;i<touch_.sketchPoints();++i){const auto a=touch_.sketchPoint(i-1),b=touch_.sketchPoint(i);scene.line(a.first,a.second,b.first,b.second,2.5f,studio::text);}
   }
   if((page_==LivePage::EQ||page_==LivePage::Dynamic)&&touch_.menu()>=0){
    constexpr int x=LiveGraphTouch::menuX,y=LiveGraphTouch::menuY,mw=LiveGraphTouch::menuW,mh=LiveGraphTouch::menuH;
    const auto& b=frame_.display.bands[std::size_t(touch_.menu())];
    const char* labels[]={b.enabled?"Bypass band":"Enable band",!dsp::dynamicType(b.type)?"No dynamics":b.dynamic?"Dynamic off":"Dynamic on","Reset band","Next slot"};
    for(int i=0;i<LiveGraphTouch::menuOptions;++i){scene.rect(x+i*mw,y,x+(i+1)*mw-2,y+mh,studio::selection);scene.text(x+i*mw+12,y+mh/2+6,17,labels[i],studio::text);}
   }
   return !scene.overflow;
  }
  using namespace live;
  mpcui::PlotRect plot=graphPlot(w,h);
  if(frame_.mode==AnalyzerMode::Goniometer)plot.height=h-2;   // no frequency labels below it
  const mpcui::PlotRange range{6-frame_.settings.range,6};
  if(!mpcui::validPlot(plot,range))return false;
  char buf[32];
  scene.cellBegin(0.f,0.f,float(w),float(h));
  scene.rect(plot.x,plot.y,plot.x+plot.width,plot.y+plot.height,plotBg);
  const bool spectral=frame_.mode==AnalyzerMode::Spectrum||frame_.mode==AnalyzerMode::RTA||frame_.mode==AnalyzerMode::StereoFrequency||frame_.mode==AnalyzerMode::Waterfall;
  const double high=std::min(20000.,frame_.fs>0?frame_.fs*.5:20000.);
  if(spectral){
   auto scale=plot;if(frame_.mode==AnalyzerMode::Waterfall)scale.height=float(waterfallFront)*(plot.height-1)+1;   // the scale of the front row
   dbGrid(scene,scale,range,frame_.settings.range>48?12:6,plot.x-8,false);freqGrid(scene,plot,high,plot.y+plot.height+19);
  }
  if(frame_.mode==AnalyzerMode::Spectrogram){
   const double hz[]={20,50,100,200,500,1000,2000,5000,10000,20000};
   for(double f:hz){if(f>high)continue;const float yy=plot.y+plot.height-1-float(std::log(f/20)/std::log(high/20))*(plot.height-1);freqLabel(f,buf,sizeof buf);textR(scene,plot.x-8,std::max(yy+4,plot.y+10.f),12,buf,dim);}
   const double rowSeconds=frame_.settings.historyRowSeconds(frame_.fs);
   constexpr int rows=AnalyzerFrame::historyRows;
   for(int age=0;age<=rows;age+=rows/4){
    if(age==0)std::snprintf(buf,sizeof buf,"0 s");
    else std::snprintf(buf,sizeof buf,"-%.2f s",age*rowSeconds);
    textC(scene,plot.x+(plot.width-1)*(1-age/float(rows)),plot.y+plot.height+19,13,buf,dim);
   }
  }
  if(frame_.mode==AnalyzerMode::Goniometer){
   const auto q=scopeSquare(plot);const float cx=q.x+q.width*.5f,cy=q.y+q.height*.5f;
   scene.frame(q.x,q.y,q.x+q.width,q.y+q.height,1,frameLine);
   scopeAxes(scene,cx,cy,q.width*.5f,false,studio::axis,white,dim);
   if(frame_.scopeZoom()>1.05f){std::snprintf(buf,sizeof buf,"x%.1f",frame_.scopeZoom());scene.text(q.x+q.width+8,q.y+q.height-4,13,buf,dim);}
  }
  if(frame_.mode==AnalyzerMode::Waveform){
   scene.line(plot.x,plot.y+plot.height*.5f,plot.x+plot.width,plot.y+plot.height*.5f,.5f,studio::axis);
   scene.text(plot.x+6,plot.y+16,13,"L",white);scene.text(plot.x+6,plot.y+plot.height*.5f+16,13,"R",dim);
   const double seconds=frame_.fs>0?AnalyzerFrame::waveColumns*128/frame_.fs:0;
   for(int k=0;k<=4;++k){
    if(k==4)std::snprintf(buf,sizeof buf,"0 s");else std::snprintf(buf,sizeof buf,"-%.2f s",seconds*(4-k)/4);
    textC(scene,plot.x+(plot.width-1)*k/4.f,plot.y+plot.height+19,13,buf,dim);
   }
  }
  scene.frame(plot.x,plot.y,plot.x+plot.width,plot.y+plot.height,1,frameLine);
  scene.cellEnd();
  // post-EQ L / R peak meters
  const auto& dd=frame_.display;
  meterPair(scene,plot,float(w),meterLevel("L",dd,2,2),meterLevel("R",dd,3,3));
  if(!emitAnalyzerMode(scene,frame_,plot,gpu::kMaxCurve))return false;
  if(frame_.mode==AnalyzerMode::Waterfall&&frame_.historyCount>0){
   // time axis of the depth rows: one row every round(1 / speed) analysis frames of 512 samples
   const double rowSeconds=frame_.settings.historyRowSeconds(frame_.fs);
   constexpr unsigned rows=AnalyzerFrame::historyRows;
   // A shallow depth leaves no room for every label: those that would touch the one before are left out.
   float previous=-1e6f;
   for(unsigned a=0;a<=rows;a+=rows/4){
    std::snprintf(buf,sizeof buf,a==0?"0 s":"-%.2f s",a*rowSeconds);
    const float base=plot.y+float(waterfallFront+waterfallDepth(frame_,a))*(plot.height-1)+4;
    if(base-previous<15.f)continue;
    previous=base;
    scene.rect(plot.x+plot.width-54,base-11,plot.x+plot.width-3,base+3,plotBg);
    textR(scene,plot.x+plot.width-6,base,12,buf,dim);
   }
  }
  if(frame_.mode==AnalyzerMode::Spectrum&&!emitCompare(scene,frame_,plot,gpu::kMaxCurve))return false;
  if(const auto text=matchText(frame_);!text.empty())live::textR(scene,plot.x+plot.width-10.f,plot.y+20.f,14,text.c_str(),studio::amber);
  return true;
 }
 // The kernel stamps a touch with the system clock. The overlay reads it up to a frame later, when the host may have written already.
 // Under a popup of the host every touch is on the host's controls.
 void noteFinger(const ov::TouchEvent& ev,HostFinger& finger,bool covered)const noexcept{
  using Event=HostFinger::Event;
  auto at=std::chrono::steady_clock::now();
  const auto system=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  if(const auto age=system-std::int64_t(ev.timeUs);ev.timeUs&&age>0&&age<1000000)at-=std::chrono::microseconds(age);
  const bool inside=!covered&&ev.x>=region_.x&&ev.x<region_.x+region_.w&&ev.y>=region_.y&&ev.y<region_.y+region_.h;
  finger.note(ev.kind==ov::TouchEvent::Down?Event::Down:ev.kind==ov::TouchEvent::Move?Event::Move:Event::Up,ev.x,ev.y,inside,at);
 }
 bool onTouch(const ov::TouchEvent& ev,ov::UiStack&,mpckit::IInstance& io,double now)override{
  SBEQ_CALLBACK("overlay view onTouch");
  auto& inst=static_cast<AnalyzerOverlayInstance&>(io);
  auto& queue=inst.graphEdits;
  const bool covered=inst.hostCovered()||io.nativeChoiceListOpen();
  noteFinger(ev,inst.finger,covered);
  if(covered){dropGesture();return false;}
  if(ev.kind==ov::TouchEvent::Down&&ev.x<panelEdge_&&live::onMeters(page_,region_.w,int(ev.x)-region_.x))return queue.push({GraphAction::ClearMeters,0,0,0,queue.generation()});
  if(page_!=LivePage::EQ&&page_!=LivePage::Dynamic)return false;
  if(!acceptsGraphInput(queue)||pendingStrokeCount_)return false;
  const auto generation=frame_.display.graphGeneration;
  if(ev.x>=panelEdge_){dropGesture();return false;}
  using Event=LiveGraphTouch::Event;
  Event event;
  switch(ev.kind){case ov::TouchEvent::Down:event=Event::Down;break;case ov::TouchEvent::Move:event=Event::Move;break;case ov::TouchEvent::Up:event=Event::Up;break;default:touch_.cancel();return false;}
  lastTouchClock_=now;if(event==Event::Down)startTouchClock_=now;
  const auto timestamp=ev.timeUs?double(ev.timeUs)/1000:now;
  const auto before=touch_.menu();
  const bool handled=touch_.event(event,ev.x-region_.x,ev.y-region_.y,timestamp,EQGraphGeometry(region_.w,region_.h,frame_.display,page_==LivePage::Dynamic),frame_.display,generation,[&](GraphEdit e){return queue.push(e);});
  gestureDirty_|=before!=touch_.menu()||touch_.sketchPoints()>0;
  if(touch_.takeSketch()){
   // Preserve the drawn frequency and gain while the control queue is full.
   const EQGraphGeometry geo(region_.w,region_.h,frame_.display,page_==LivePage::Dynamic);
   pendingStrokeCount_=touch_.sketchPoints();pendingStrokeSince_=now;
   for(unsigned i=0;i<pendingStrokeCount_;++i){const auto q=touch_.sketchPoint(i);pendingStroke_[i]={float(geo.frequency(q.first)),float(geo.gain(q.second))};}
   submitStroke(queue,now);
   gestureDirty_=true;
  }
  return handled;
 }
 bool onWheel(int x,int y,int notches,ov::UiStack&,mpckit::IInstance& io,double)override{
  SBEQ_CALLBACK("overlay view onWheel");
  if(page_!=LivePage::EQ&&page_!=LivePage::Dynamic)return false;
  auto& inst=static_cast<AnalyzerOverlayInstance&>(io);
  auto& queue=inst.graphEdits;
  if(inst.hostCovered()||io.nativeChoiceListOpen()){dropGesture();return false;}
  if(!acceptsGraphInput(queue)||pendingStrokeCount_||touch_.fingerDown()||touch_.menu()>=0||x>=panelEdge_||!notches)return false;
  const auto slot=std::min(frame_.display.dynamicSlot,frame_.display.bands.size()-1);
  const auto& b=frame_.display.bands[slot];
  const EQGraphGeometry geo(region_.w,region_.h,frame_.display,page_==LivePage::Dynamic);
  x-=region_.x;y-=region_.y;
  if(!b.present||b.frequency<=0||!geo.inside(x,y))return false;
  const auto yy=geo.markerY(b.markerDb);
  if(!b.hasQ(page_==LivePage::Dynamic))return false;
  if(std::hypot(x-geo.markerX(b.frequency),y-yy)>LiveGraphTouch::bandRadius&&std::hypot(x-geo.qX(b.frequency),y-yy)>LiveGraphTouch::handleRadius)return false;
  return queue.push({GraphAction::Q,slot,std::pow(2.,std::clamp(notches,-32,32)/8.),0,frame_.display.graphGeneration,b.id});
 }
 bool fingerDown()const noexcept override{return touch_.fingerDown();}
 void onTick(ov::UiStack&,mpckit::IInstance& io,double now)override{
  SBEQ_CALLBACK("overlay view onTick");
  if(page_!=LivePage::EQ&&page_!=LivePage::Dynamic)return;
  auto& inst=static_cast<AnalyzerOverlayInstance&>(io);
  if(inst.hostCovered()||io.nativeChoiceListOpen()){dropGesture();return;}
  auto& queue=inst.graphEdits;
  if(!acceptsGraphInput(queue))return;
  if(now-startTouchClock_>=500)gestureDirty_|=touch_.hold();
  if(now-lastTouchClock_>2000){if(touch_.menu()>=0)touch_.abandonCapture();else touch_.cancel();}
 }
 void dropGesture()noexcept override{gestureDirty_|=touch_.menu()>=0||touch_.sketchPoints()>0;touch_.cancel();pendingStrokeCount_=0;}
 void onHidden()override{dropGesture();}
 void render(uint32_t* canvas,int w,int h)override{
  SBEQ_CALLBACK("overlay view render");
  auto data=std::make_unique<gpu::SceneData>();gpu::SceneBuilder scene(*data);
  if(!describe(scene,0,w,h)){std::fill_n(canvas,size_t(w)*h,(0xff000000u | studio::canvasRgb));return;}
  std::vector<uint32_t> pixels;ov::renderScene(*data,pixels);
  std::copy(pixels.begin(),pixels.end(),canvas);
  SBEQ_ONCE_LOG(Info,"overlay first frame emitted w=%d h=%d",w,h);
 }
 uint32_t hash()const noexcept override{return static_cast<uint32_t>(frame_.sequence)^static_cast<uint32_t>(frame_.display.revision*16777619u)^static_cast<uint32_t>(frame_.mode)^static_cast<uint32_t>(touch_.menu()+1)*0x9e3779b9u^static_cast<uint32_t>(touch_.sketchPoints())*0x85ebca6bu;}
 void writeStatus(std::ostream& out)const override{out<<"analyzer_frame: "<<frame_.sequence<<'\n';}
 void writeDump(std::ostream&)const override{}
};
class AnalyzerPages final:public mpckit::IPageSet {
 // Absolute screen coordinates: tab-local y + 110.
 const mpckit::PageDef pages_[6]={
  {"eq-main","EQ",101,1,{12,174,1256,328},true,{{{16,178,6,6},0x18b451,studio::canvasRgb},{{1254,178,6,6},0xf08323,studio::canvasRgb}},{28,178,6,6}},
  {"eq-dynamic","DYNAMIC",102,1,{12,174,1256,328},true,{{{16,178,6,6},0x37b451,studio::canvasRgb},{{1254,178,6,6},0xf0a323,studio::canvasRgb}},{28,178,6,6}},
  {"eq-analyzer","ANALYZER",100,1,{12,174,1256,380},true,{{{16,178,6,6},0x29b75e,studio::canvasRgb},{{1254,178,6,6},0xe86a29,studio::canvasRgb}},{28,178,6,6}},
  {"eq-stereo","STEREO",103,1,{12,174,1256,380},true,{{{16,178,6,6},0x57b451,studio::canvasRgb},{{1254,178,6,6},0xf0c323,studio::canvasRgb}},{28,178,6,6}},
  {"eq-output","OUTPUT",104,1,{12,174,1256,380},true,{{{16,178,6,6},0x77b451,studio::canvasRgb},{{1254,178,6,6},0xf0e323,studio::canvasRgb}},{28,178,6,6}},
  // Fullscreen graph (toolbar Fullscreen): the same EQ tab, its own markers (the skin shows them while view_fullscreen is on and hides the eq-main markers); the region grows over the panels
  {"eq-full","EQ FULL",105,1,{12,174,1256,552},true,{{{16,178,6,6},0x97b451,studio::canvasRgb},{{1254,178,6,6},0xf06323,studio::canvasRgb}},{28,178,6,6}}
 };
 const mpckit::InstanceColours colours_{};
public:
 int numPages()const noexcept override{return 6;}
 const mpckit::PageDef& page(int i)const noexcept override{return pages_[std::clamp(i,0,5)];}
 const mpckit::InstanceColours& instanceColours()const noexcept override{return colours_;}
};
class AnalyzerFactory final:public mpckit::IPageFactory {
public:
 std::unique_ptr<ov::IView> make(const mpckit::PageDef& p)const override{auto mode=p.kind==101||p.kind==105?LivePage::EQ:p.kind==102?LivePage::Dynamic:p.kind==103?LivePage::Stereo:p.kind==104?LivePage::Output:LivePage::Analyzer;return std::make_unique<AnalyzerView>(mode,p.name,p.region);}
 size_t liveBytes()const noexcept override{return sizeof(AnalyzerFrame);}
};
inline int attachAnalyzer(AnalyzerOverlayInstance& instance){
 static const AnalyzerPages pages;
 static AnalyzerFactory factory;
 static const mpckit::Branding branding{"synthyboyeq","synthyboyeq-overlay-gpu","SYNTHYBOYEQ_MPC_Q_KNOBS"};
 static bool statusRegistered=false;
 if(!statusRegistered){
  statusRegistered=true;
  ov::Service::instance().setStatus([]{
   auto& bridge=FileHostBridge::instance();
   bridge.pollState();
   const auto st=bridge.state();
   std::string out="host_bridge: ";
   out+=st.live?"connected\n":"not connected\n";
   if(st.live){
    if(!st.mode.empty())out+="host_mode: "+st.mode+"\n";
    if(!st.popup.empty())out+="host_popup: "+st.popup+"\n";
    if(!st.version.empty())out+="host_version: "+st.version+"\n";
   }
   return out;
  });
 }
 return ov::Service::instance().attach(&instance,&pages,&factory,&branding);
}
inline bool detachAnalyzer(AnalyzerOverlayInstance& instance){return ov::Service::instance().detach(&instance);}
}


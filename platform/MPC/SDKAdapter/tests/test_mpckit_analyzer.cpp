#include <SDKAdapter/MpcKitAnalyzer.h>
#include <SDKAdapter/GraphHostEdit.h>
#include <cstdlib>
// The regions of the skin: the graph of the EQ page (0) and the taller picture of the pages without band chips.
static const mpckit::Rect graph=synthyboy::mpc::AnalyzerPages{}.page(0).region;
static const int GraphX=graph.x,GraphY=graph.y,GraphW=graph.w,GraphH=graph.h,PageH=synthyboy::mpc::AnalyzerPages{}.page(2).region.h;
int main(){
 using namespace synthyboy;
 using namespace synthyboy::mpc;
 AnalyzerPages pages;std::string why;
 if(!mpckit::validatePages(pages,why))return 1;
 AnalyzerOverlayInstance instance;
 AnalyzerFrame frame{};frame.valid=true;frame.fs=48000;frame.sequence=42;
 frame.pre.fill(-18);frame.post.fill(-30);instance.mailbox.publish(frame);
 AnalyzerFrame read{};
 if(!instance.readLive(&read,sizeof read)||read.sequence!=42)return 2;
 AnalyzerFactory factory;auto view=factory.make(pages.page(2));
 ov::ViewInput input;input.live=&read;input.instance=&instance;input.io=&instance;
 if(!view->update(input)||!view->valid())return 3;
 auto data=std::make_unique<gpu::SceneData>();gpu::SceneBuilder scene(*data);
 if(!view->describe(scene,0,1240,500)||scene.overflow||data->numPoints!=512)return 4;
 std::vector<uint32_t> pixels(1240*500);
 view->render(pixels.data(),1240,500);
 if(std::all_of(pixels.begin(),pixels.end(),[&](uint32_t x){return x==pixels.front();}))return 5;
 for(int mode=1;mode<=6;++mode){frame.mode=static_cast<AnalyzerMode>(mode);frame.sequence++;frame.rtaCount=30;frame.rta.fill(-30);frame.historyCount=AnalyzerFrame::historyRows;instance.mailbox.publish(frame);if(!instance.readLive(&read,sizeof read)||!view->update(input))return 8;gpu::SceneBuilder next(*data);if(!view->describe(next,0,1240,500)||next.overflow)return 9;}
 // The scope: M upwards, S sideways, L to the upper left. A left-only signal therefore clips at the left and top edges.
 for(int page:{2,3}){
  auto scope=factory.make(pages.page(page));
  AnalyzerFrame& sample=read;
  sample.mode=AnalyzerMode::Goniometer;sample.display.stereoValid=sample.display.eqValid=true;
  sample.scope.fill(dsp::goniometerPoint(8.f,0.f));sample.scopeCount=AnalyzerFrame::scopePoints;sample.scopePeak=4.f;
  ++sample.sequence;
  if(!scope->update(input))return 88;
  gpu::SceneBuilder axes(*data);
  const int height=PageH;
  if(!scope->describe(axes,page,GraphW,height)||axes.overflow)return 89;
  unsigned labels=0,clipped=0;
  for(unsigned i=0;i<data->numOps;++i){
   const auto& op=data->ops[i];
   if(op.op==gpu::kOpRect&&op.f[2]-op.f[0]==2.f&&op.f[3]-op.f[1]==2.f&&(op.rgba>>8)==(studio::mint>>8)){
    // Analyzer: a 346 pixel square in the middle of the 1106 x 378 plot. Stereo: a circle in the 298 pixel box. The same half side on both axes.
    const float cx=page==2?426.f+172.5f:149.f,cy=page==2?17.f+172.5f:202.f,half=page==2?172.5f:108.f*.9f;
    if(std::abs(op.f[0]+1-(cx-half))>.01f||std::abs(op.f[1]+1-(cy-half))>.01f)return 91;
    ++clipped;
   }
   if(op.op!=gpu::kOpText)continue;
   const auto text=gpu::textString(*data,op);
   const float cx=page==2?599.f:149.f,cy=page==2?190.f:202.f;
   if(text=="M"&&op.f[1]<cy)labels|=1;
   if(text=="L"&&op.f[0]<cx&&op.f[1]<cy)labels|=2;
   if(text=="R"&&op.f[0]>cx&&op.f[1]<cy)labels|=4;
   if(text=="S")labels|=op.f[0]<cx?8:16;
  }
  if(labels!=31||clipped!=AnalyzerFrame::scopePoints)return 90;
 }
 // The dB scale of the waterfall is the scale of its front row, which takes the front part of the plot height (352 pixels above the frequency labels).
 {
  auto fall=factory.make(pages.page(2));
  read.mode=AnalyzerMode::Waterfall;read.settings.range=96;++read.sequence;
  if(!fall->update(input))return 95;
  gpu::SceneBuilder page(*data);if(!fall->describe(page,2,GraphW,PageH)||page.overflow)return 96;
  float top=0,low=0;
  for(unsigned i=0;i<data->numOps;++i){
   const auto& op=data->ops[i];if(op.op!=gpu::kOpText||op.f[0]>60)continue;
   const auto text=gpu::textString(*data,op);if(text=="0")top=op.f[1];if(text=="-84")low=op.f[1];
  }
  if(std::abs(low-top-float(waterfallFront)*84/96*351)>1.5f)return 97;
 }
 // The correlation block of the Stereo page keeps clear of the frequency labels above it and of the box edge below it.
 {
  auto stereo=factory.make(pages.page(3));++read.sequence;
  if(!stereo->update(input))return 92;
  gpu::SceneBuilder page(*data);if(!stereo->describe(page,3,GraphW,PageH)||page.overflow)return 93;
  float labels=0,caption=0,scale=0;
  for(unsigned i=0;i<data->numOps;++i){
   const auto& op=data->ops[i];if(op.op!=gpu::kOpText)continue;
   const auto text=gpu::textString(*data,op);
   if(text=="1k")labels=op.f[1];if(text=="PHASE CORRELATION")caption=op.f[1];if(text=="+0.5")scale=op.f[1];
  }
  if(!labels||caption-14<labels+4||scale<caption+14||scale>PageH-4)return 94;
 }
 // At 48 kHz, 192 history frames cover 2.05 s at full speed or
 // 4.10 s when every second 512-sample hop is published.
 frame.mode=AnalyzerMode::Spectrogram;
 for(double speed:{1.,.5}){
  frame.settings.speed=speed;++frame.sequence;instance.mailbox.publish(frame);
  if(!instance.readLive(&read,sizeof read)||!view->update(input))return 76;
  gpu::SceneBuilder history(*data);
  if(!view->describe(history,2,GraphW,PageH)||history.overflow)return 77;
  float oldest=-1,now=-1;
  for(unsigned i=0;i<data->numOps;++i){
   const auto& op=data->ops[i];
   if(op.op!=gpu::kOpText)continue;
   const auto text=gpu::textString(*data,op);
   if(text==(speed==1.?"-2.05 s":"-4.10 s"))oldest=op.f[0];
   if(text=="0 s")now=op.f[0];
  }
  if(oldest<0||now<=oldest)return 78;
 }
 frame.settings.speed=1.;
 frame.valid=false;instance.mailbox.publish(frame);
 if(instance.readLive(&read,sizeof read))return 6;
 input.live=nullptr;if(!view->update(input)||view->valid())return 7;
 // Meter and dynamic telemetry are useful before the first FFT. Identical
 // frames stay idle, and losing the live stream clears exactly once.
 for(int page:{1,4}){
  auto item=factory.make(pages.page(page));
  auto& ready=page==1?frame.display.dynamicValid:frame.display.meterValid;
  ready=true;input.live=&frame;
  if(!item->update(input)||!item->valid()||item->update(input))return 84;
  ready=false;
  if(!item->update(input)||item->valid()||item->update(input))return 85;
  ready=true;
  if(!item->update(input)||!item->valid())return 86;
  input.live=nullptr;
  if(!item->update(input)||item->valid()||item->update(input))return 87;
  ready=false;
 }
 frame.display.eqValid=frame.display.meterValid=frame.display.dynamicValid=frame.display.stereoValid=true;
 frame.display.revision=1;frame.display.peaks.fill(.5f);frame.display.rms.fill(.25f);frame.display.dynamicGainDb=-6;frame.display.detectorDb=-12;
 for(int page:{0,1,3,4}){auto item=factory.make(pages.page(page));input.live=&frame;item->update(input);if(!item->valid())return 10;gpu::SceneBuilder actual(*data);if(!item->describe(actual,page,pages.page(page).region.w,pages.page(page).region.h)||actual.overflow||data->numOps<3)return 11;}
 // Worst-case EQ: all 24 dynamic bands, spectrum and independent L/R curves.
 // The actual upstream scene must remain within its protocol budgets.
 plugin::PluginConfig cfg;
 plugin::EQTelemetry telemetry{};
 for(std::size_t slot=0;slot<cfg.bands.size();++slot){
  auto& b=cfg.bands[slot].emplace();
  b.id=static_cast<std::uint32_t>(slot+1);
  b.frequency=40*std::pow(300.,slot/double(cfg.bands.size()-1));
  b.gain=slot%2?6:-6;b.placement=slot%2?dsp::Placement::Left:dsp::Placement::Right;
  auto& d=cfg.dynamics[slot].emplace();
  d.frequency=b.frequency;d.q=b.q;d.placement=b.placement;d.enabled=true;d.rangeDb=-12;
  telemetry.dynamic[slot].appliedGainDb=-6;
 }
 frame.valid=true;frame.settings.source=0;frame.pre.fill(-18);frame.post.fill(-30);
 frame.display.graphGeneration=instance.graphEdits.generation();
 if(!frame.display.sampleEQ(cfg,48000,&telemetry))return 12;
 frame.display.read(telemetry,cfg,23);
 auto eq=factory.make(pages.page(0));input.live=&frame;eq->update(input);
 gpu::SceneBuilder full(*data);
 if(!eq->describe(full,0,GraphW,GraphH)||full.overflow||data->numPoints>gpu::kMaxVertices||data->numOps>gpu::kMaxOps)return 13;
 unsigned ranges=0;for(unsigned i=0;i<data->numOps;++i)if(data->ops[i].op==gpu::kOpBand)++ranges;
 if(ranges!=24)return 14;
 // All spectral gain columns must fit alongside the 24-band dynamic scene.
 {
  auto dynamic=factory.make(pages.page(1));
  cfg.advanced.spectralFFT=telemetry.spectral.fftSize=8192;
  telemetry.spectral.gainDb.fill(-6.f);
  frame.display.sampleEQ(cfg,48000,&telemetry);
  frame.display.read(telemetry,cfg,23);
  dynamic->update(input);
  gpu::SceneBuilder measured(*data);
  if(!dynamic->describe(measured,1,GraphW,GraphH)||measured.overflow)return 81;
  unsigned bars=0;
  for(unsigned i=0;i<data->numOps;++i){
   const auto& op=data->ops[i];
   if(op.op==gpu::kOpRect&&op.rgba==studio::alpha(live::purple,180))++bars;
  }
  if(bars!=telemetry.spectral.columns)return 82;
  // The threshold area is drawn for a manual threshold only. The gain column fills in the direction of the band's Range.
  const auto drawn=[&](std::uint32_t op,auto&& match){
   dynamic->update(input);gpu::SceneBuilder s(*data);if(!dynamic->describe(s,1,GraphW,GraphH)||s.overflow)return -1;
   int n=0;for(unsigned i=0;i<data->numOps;++i)n+=data->ops[i].op==op&&match(data->ops[i]);return n;
  };
  const auto area=[](const gpu::SceneOp& o){return o.rgba==studio::alpha(live::pink,34);};
  const auto led=[](const gpu::SceneOp& o){return o.f[0]==GraphW-113.f&&o.f[2]==GraphW-106.f;};
  if(drawn(gpu::kOpBand,area)!=1)return 88;
  const int reduced=drawn(gpu::kOpRect,led);
  cfg.advanced.spectral.autoThreshold=true;for(auto& d:cfg.dynamics)d->rangeDb=12;
  frame.display.sampleEQ(cfg,48000,&telemetry);
  frame.display.read(telemetry,cfg,23);
  if(drawn(gpu::kOpBand,area)!=0||reduced<8||drawn(gpu::kOpRect,led)!=0)return 89;
  for(auto& t:telemetry.dynamic)t.appliedGainDb=6;
  frame.display.sampleEQ(cfg,48000,&telemetry);
  frame.display.read(telemetry,cfg,23);
  if(drawn(gpu::kOpRect,led)!=reduced)return 90;
  cfg.advanced.spectral.autoThreshold=false;for(auto& d:cfg.dynamics)d->rangeDb=-12;for(auto& t:telemetry.dynamic)t.appliedGainDb=-6;
  cfg.advanced.spectralFFT=0;
  frame.display.sampleEQ(cfg,48000,&telemetry);
  frame.display.read(telemetry,cfg,23);
  if(frame.display.spectral.fftSize)return 83;
 }
 frame.display.read(telemetry,cfg,0);
 if(!eq->update(input))return 15;
 gpu::SceneBuilder selection(*data);if(!eq->describe(selection,0,GraphW,GraphH)||selection.overflow)return 16;
 std::vector<uint32_t> eqPixels(GraphW*GraphH);eq->render(eqPixels.data(),GraphW,GraphH);
 if(std::all_of(eqPixels.begin(),eqPixels.end(),[&](uint32_t x){return x==eqPixels.front();}))return 17;
 // Exercise real upstream IView entry points, absolute screen pixels and
 // the same layout used by render. The consumer sees stable slot identities.
 ov::UiStack ui;
 using Touch=ov::TouchEvent;
 EQGraphGeometry geometry(GraphW,GraphH,frame.display.eqHighHz);
 const auto& active=frame.display.bands[0];
 const int mx=GraphX+int(std::lround(geometry.markerX(active.frequency)));
 const int my=GraphY+int(std::lround(geometry.markerY(active.markerDb)));
 auto touch=[&](Touch::Kind kind,int x,int y,int ms){return eq->onTouch({kind,x,y,uint64_t(ms)*1000},ui,instance,ms);};
 GraphEdit command;
 auto pop=[&](GraphAction action){return instance.graphEdits.pop(command)&&command.action==action;};
 if(touch(Touch::Down,10,10,10)||eq->fingerDown())return 18;
 if(!touch(Touch::Down,mx,my,100)||!eq->fingerDown()||!pop(GraphAction::Select)||command.slot!=0)return 19;
 if(!touch(Touch::Move,mx+22,my-9,150)||!pop(GraphAction::Move)||command.a<=1||command.b<=0)return 20;
 if(!touch(Touch::Up,mx+22,my-9,180)||eq->fingerDown()||instance.graphEdits.pop(command))return 21;
 // With an isolated band, the handles are unambiguous and follow the renderer.
 auto isolated=frame;for(std::size_t i=1;i<isolated.display.bands.size();++i)isolated.display.bands[i]={};
 input.live=&isolated;eq->update(input);
 const int qx=GraphX+int(std::lround(geometry.qX(active.frequency)));
 isolated.display.bands[1]=active;isolated.display.bands[1].frequency=geometry.frequency(qx-GraphX);
 ++isolated.display.revision;eq->update(input);
 if(!touch(Touch::Down,qx,my,200)||!touch(Touch::Move,qx+20,my,230)||!pop(GraphAction::Q)||command.a<=1)return 22;
 touch(Touch::Up,qx+20,my,240);
 isolated.display.bands[1]={};++isolated.display.revision;eq->update(input);
 const int ry=GraphY+int(std::lround(geometry.rangeY(active.markerDb,active.rangeDb)));
 if(!touch(Touch::Down,mx,ry,250)||!touch(Touch::Move,mx,ry+8,280)||!pop(GraphAction::Range)||command.a>=0)return 23;
 touch(Touch::Up,mx,ry+8,290);
 if(!touch(Touch::Down,500,280,400)||!touch(Touch::Up,500,280,450)||!touch(Touch::Down,502,281,550)||!touch(Touch::Up,502,281,600)||!pop(GraphAction::Add)||command.a<=20)return 24;
 if(!touch(Touch::Down,mx,my,700)||!pop(GraphAction::Select))return 25;
 eq->onTick(ui,instance,1250);
 if(!touch(Touch::Up,mx,my,1300)||instance.graphEdits.pop(command))return 25;
 gpu::SceneBuilder menu(*data);if(!eq->describe(menu,0,GraphW,GraphH)||menu.overflow)return 26;
 if(!touch(Touch::Down,GraphX+LiveGraphTouch::menuX+LiveGraphTouch::menuW+8,GraphY+LiveGraphTouch::menuY+8,1400))return 27;
 if(instance.graphEdits.pop(command)||!touch(Touch::Up,GraphX+LiveGraphTouch::menuX+LiveGraphTouch::menuW+8,GraphY+LiveGraphTouch::menuY+8,1450)||!pop(GraphAction::ToggleDynamic)||command.slot!=0)return 28;
 touch(Touch::Down,mx,my,1500);if(!pop(GraphAction::Select))return 29;
 eq->onHidden();if(eq->fingerDown()||touch(Touch::Move,mx+15,my,1550)||instance.graphEdits.pop(command))return 30;
 touch(Touch::Down,mx,my,1600);if(!pop(GraphAction::Select))return 31;
 input.panelEdgeX=400;eq->update(input);if(eq->fingerDown()||touch(Touch::Down,500,280,1650))return 32;
 input.panelEdgeX=1280;eq->update(input);
 touch(Touch::Down,mx,my,1700);if(!pop(GraphAction::Select))return 33;
 instance.graphEdits.invalidate();
 if(touch(Touch::Move,mx+20,my,1730)||instance.graphEdits.pop(command))return 34;
 // A reused ID in a stale display cannot start a new gesture or wheel edit.
 if(touch(Touch::Down,mx,my,1750)||eq->onWheel(mx,my,2,ui,instance,1770)||instance.graphEdits.pop(command))return 94;
 isolated.display.graphGeneration=instance.graphEdits.generation();eq->update(input);
 if(!eq->onWheel(mx,my,2,ui,instance,1800)||!pop(GraphAction::Q)||command.a<=1)return 45;
 isolated.display.bands[0].staticQ=false;++isolated.display.revision;eq->update(input);
 if(eq->onWheel(mx,my,2,ui,instance,1801)||instance.graphEdits.pop(command))return 99;
 isolated.display.bands[0].staticQ=true;++isolated.display.revision;eq->update(input);
 // The page check reports the views to every instance. The popup of a list covers the page, and its end gives the graph back.
 {
  auto other=std::make_unique<AnalyzerOverlayInstance>();
  other->nativeScreenShown(0);other->listOpened(1);
  instance.nativeScreenShown(0);
  if(!touch(Touch::Down,mx,my,1810)||!pop(GraphAction::Select))return 68;
  instance.listOpened(1);
  if(instance.graphEdits.generation()==command.generation)return 75;
  eq->update(input);
  if(eq->valid())return 100;
  if(eq->fingerDown()||touch(Touch::Down,mx,my,1820)||eq->onWheel(mx,my,1,ui,instance,1830)||instance.graphEdits.pop(command))return 69;
  instance.nativeScreenShown(-1);
  if(!instance.nativeChoiceListOpen()||instance.takeNativePopupClose())return 70;
  instance.listSession.chosen();
  if(!instance.takeNativePopupClose()||instance.takeNativePopupClose()||other->takeNativePopupClose())return 71;
  instance.nativeScreenShown(5);
  if(instance.nativeChoiceListOpen()||!other->nativeChoiceListOpen())return 72;
  isolated.display.graphGeneration=instance.graphEdits.generation();
  if(!eq->update(input)||!eq->valid())return 101;
  if(!eq->onWheel(mx,my,1,ui,instance,1840)||!pop(GraphAction::Q))return 74;
 }
 // A finished stroke survives a full command queue and keeps the captured
 // frequency and gain when the viewport changes before it can be published.
 {
  isolated.display.graphGeneration=instance.graphEdits.generation();
  isolated.display.view.sketch=true;++isolated.display.revision;eq->update(input);
  const auto generation=instance.graphEdits.generation();
  const GraphEdit filler{GraphAction::Pan,0,0,0,generation};
  for(int i=0;i<127;++i)if(!instance.graphEdits.push(filler))return 95;
  if(!touch(Touch::Down,300,280,1900)||!touch(Touch::Up,600,300,1960))return 96;
  isolated.display.highHz=2000;++isolated.display.revision;eq->update(input);
  for(int i=0;i<127;++i)if(!pop(GraphAction::Pan))return 97;
  input.nowMs=2000;eq->update(input);
  GraphStroke stroke;
  if(!instance.graphEdits.pop(command,&stroke)||command.action!=GraphAction::SketchApply||
     command.a!=2||command.generation!=generation||std::abs(stroke[0].first-geometry.frequency(300-GraphX))>.001||
     std::abs(stroke[0].second-geometry.gain(280-GraphY))>.001||instance.graphEdits.pop(command))return 98;
  isolated.display.highHz=frame.display.highHz;isolated.display.view.sketch=false;
 }
 // Stable normalized command staging: add never overwrites an edited bypassed
 // band; Q/range clamps; reset restores the exact factory slot.
 GraphStaticValues values{};DynamicHostValues dynamics{};
 for(std::size_t i=0;i<values.size();++i)if(!stageGraphEdit({GraphAction::Reset,i},values,dynamics))return 35;
 const auto firstDefault=values[0],secondDefault=values[1];const auto dynamicDefault=dynamics[1];
 if(!stageGraphEdit({GraphAction::Move,0,2,3},values,dynamics)||values[0]==firstDefault)return 36;
 const auto bypassed=values[0];
 auto added=stageGraphEdit({GraphAction::Add,0,1000,8},values,dynamics);
 if(!added||*added!=1||values[0]!=bypassed)return 37;
 if(!stageGraphEdit({GraphAction::ToggleDynamic,1},values,dynamics)||!stageGraphEdit({GraphAction::Range,1,-1000},values,dynamics)||dynamics[1][1]!=0)return 38;
 if(!stageGraphEdit({GraphAction::Q,1,1e6},values,dynamics)||values[1][std::size_t(plugin::BandParameter::Q)]!=1)return 39;
 if(!stageGraphEdit({GraphAction::Reset,1},values,dynamics)||values[1]!=secondDefault||dynamics[1]!=dynamicDefault)return 40;
 auto queue=std::make_unique<GraphEditQueue>();GraphEdit queued{GraphAction::Select,2,0,0,queue->generation()};
 for(int i=0;i<127;++i)if(!queue->push(queued))return 41;
 if(queue->push(queued))return 42;
 for(int i=0;i<127;++i)if(!queue->pop(command)||command.slot!=2)return 43;
 if(queue->pop(command))return 44;
 LiveGraphTouch saturated;
 auto reject=[](GraphEdit){return false;};
 auto accept=[](GraphEdit){return true;};
 const auto& d=isolated.display;
 const auto localX=mx-GraphX,localY=my-GraphY;
 if(!saturated.event(LiveGraphTouch::Event::Down,localX,localY,10,geometry,d,1,accept))return 46;
 if(!saturated.event(LiveGraphTouch::Event::Up,localX+16,localY-8,20,geometry,d,1,reject)||saturated.fingerDown())return 47;
 unsigned flushed=0;
 if(!saturated.flush(1,[&](GraphEdit e){++flushed;return e.action==GraphAction::Move&&e.a>1&&e.b>0;})||flushed!=1)return 48;
 // ---- graph view: range, zoom window, multi-select, piano snap, sketch, pan, Dynamic-page drag, fullscreen page
 {
  using Event=LiveGraphTouch::Event;
  std::vector<GraphEdit> out;auto rec=[&](GraphEdit e){out.push_back(e);return true;};
  // the visible window and the display range follow GraphView
  GraphView gv;gv.rangeDb=6;gv.zoom=2;gv.pan=1;
  if(!frame.display.sampleEQ(cfg,48000,&telemetry,&gv)||frame.display.lowHz<=20||std::abs(frame.display.highHz-frame.display.eqHighHz)>1e-6)return 50;
  const EQGraphGeometry zoomed(GraphW,GraphH,frame.display);
  if(zoomed.range.topDb!=6||std::abs(zoomed.low-frame.display.lowHz)>1e-9||std::abs(zoomed.frequency(zoomed.plot.x)-frame.display.lowHz)>1e-6||zoomed.visible(20))return 51;
  if(!frame.display.sampleEQ(cfg,48000,&telemetry))return 52;
  // multi-select: a band outside the set is added at the touch; its release does not remove it again; a tap on a member removes it
  auto vd=isolated.display;vd.view.multi=true;vd.view.selected=0;
  LiveGraphTouch multi;
  if(!multi.event(Event::Down,localX,localY,10,geometry,vd,1,rec)||out.size()!=1||out[0].action!=GraphAction::ToggleSelect)return 53;
  multi.event(Event::Up,localX,localY,60,geometry,vd,1,rec);if(out.size()!=1)return 54;
  vd.view.selected=1;out.clear();LiveGraphTouch member;
  member.event(Event::Down,localX,localY,10,geometry,vd,1,rec);if(!out.empty())return 55;
  member.event(Event::Up,localX,localY,60,geometry,vd,1,rec);if(out.size()!=1||out[0].action!=GraphAction::ToggleSelect)return 56;
  // piano snap: the drag sends the absolute target, already on a note
  vd=isolated.display;vd.view.piano=true;out.clear();LiveGraphTouch piano;
  piano.event(Event::Down,localX,localY,10,geometry,vd,1,rec);piano.event(Event::Move,localX+22,localY-9,50,geometry,vd,1,rec);
  const auto moveTo=std::find_if(out.begin(),out.end(),[](const GraphEdit& e){return e.action==GraphAction::MoveTo;});
  if(moveTo==out.end()||std::abs(*dsp::pianoSnap(moveTo->a)-moveTo->a)>1e-6*moveTo->a)return 57;
  // Dynamic page: a drag of a dynamic band moves frequency and threshold
  vd=isolated.display;out.clear();LiveGraphTouch dynamic;dynamic.dynamicPage=true;
  dynamic.event(Event::Down,localX,localY,10,geometry,vd,1,rec);dynamic.event(Event::Move,localX+22,localY-9,50,geometry,vd,1,rec);
  const auto threshold=std::find_if(out.begin(),out.end(),[](const GraphEdit& e){return e.action==GraphAction::MoveThreshold;});
  if(threshold==out.end()||threshold->a<=1||threshold->b<=0)return 58;
  // EQ Sketch: a stroke in the plot is collected and handed over once, nothing is sent while drawing
  vd=isolated.display;vd.view.sketch=true;out.clear();LiveGraphTouch sketch;
  sketch.event(Event::Down,geometry.plot.x+100,geometry.plot.y+80,10,geometry,vd,1,rec);
  for(int k=1;k<=6;++k)sketch.event(Event::Move,geometry.plot.x+100+k*40,geometry.plot.y+80-k*6,10+k*10,geometry,vd,1,rec);
  sketch.event(Event::Up,geometry.plot.x+340,geometry.plot.y+44,100,geometry,vd,1,rec);
  if(!out.empty()||!sketch.takeSketch()||sketch.sketchPoints()<6||sketch.takeSketch())return 59;
  // Pan: an empty drag of a zoomed graph
  vd=isolated.display;vd.view.zoom=2;out.clear();LiveGraphTouch pan;
  pan.event(Event::Down,geometry.plot.x+500,geometry.plot.y+geometry.plot.height-6,10,geometry,vd,1,rec);
  pan.event(Event::Move,geometry.plot.x+560,geometry.plot.y+geometry.plot.height-6,40,geometry,vd,1,rec);
  if(out.empty()||out.back().action!=GraphAction::Pan||out.back().a>=0)return 60;
  // staging: MoveTo is absolute (Hz), MoveThreshold changes the threshold of an enabled dynamic band
  GraphStaticValues sv{};DynamicHostValues sd{};
  for(std::size_t i=0;i<sv.size();++i)stageGraphEdit({GraphAction::Reset,i},sv,sd);
  stageGraphEdit({GraphAction::ToggleDynamic,3},sv,sd);
  const float thresholdBefore=sd[3][0];
  if(!stageGraphEdit({GraphAction::MoveThreshold,3,1.5,10},sv,sd)||sd[3][0]<=thresholdBefore)return 61;
  if(!stageGraphEdit({GraphAction::MoveTo,3,440,0},sv,sd))return 62;
  const auto hz=plugin::ParameterRegistry::fromNormalized(plugin::BandParameter::Frequency,sv[3][std::size_t(plugin::BandParameter::Frequency)]);
  if(!hz||std::abs(*hz-440)>.5)return 63;
  // the fullscreen page (own marker pair, larger region) draws the same graph with keyboard guides, multi-select rings and the zoomed window
  const auto& fullDef=pages.page(5);
  if(fullDef.region.h<=pages.page(0).region.h||std::string(fullDef.name)!="eq-full")return 64;
  auto shown=isolated;shown.display.view.keys=false;
  auto fullView=factory.make(fullDef);input.live=&shown;fullView->update(input);
  gpu::SceneBuilder plain(*data);if(!fullView->describe(plain,5,fullDef.region.w,fullDef.region.h)||plain.overflow)return 65;
  const auto plainOps=data->numOps;
  shown.display.view.keys=true;shown.display.view.multi=true;shown.display.view.selected=1;++shown.display.revision;fullView->update(input);
  gpu::SceneBuilder keyed(*data);if(!fullView->describe(keyed,5,fullDef.region.w,fullDef.region.h)||keyed.overflow||data->numOps<=plainOps+20)return 66;
  // every band colour comes from BandPalette.def
  if(bandRgba(0)!=((bandColour(0).rgb<<8)|255)||bandColour(3).rgb==bandColour(0).rgb||bandColour(23).rgb!=bandColour(17).rgb)return 67;
 }
 // Host bridge hides overlay, drops gestures/touches, and closes open popups before evdev fallback.
 {
  struct FakeBridge final:IHostBridge{
   HostBridgeState st;int closes=0;
   void pollState()override{}
   bool live()const noexcept override{return st.live;}
   HostBridgeState state()const override{return st;}
   bool closePopup(int,int)override{++closes;return st.live;}
   bool showToast(const std::string&,const std::string& = {})override{return st.live;}
   bool requestMode(const std::string&)override{return st.live;}
   bool pressFKey(int)override{return st.live;}
  } fake;
  instance.hostBridge=&fake;
  instance.mailbox.publish(isolated);
  fake.st={true,"3.11","Track Edit","Q-Links"};
  if(!instance.readLive(&read,sizeof read))return 102;
  fake.st={true,"3.11","Main",""};
  instance.mailbox.publish(isolated);
  if(instance.readLive(&read,sizeof read))return 103;
  eq->update(input);
  input.live=nullptr;eq->update(input);
  if(eq->valid())return 104;
  if(eq->onTouch({Touch::Down,GraphX+GraphW-20,GraphY+40,1000},ui,instance,1))return 105;
  fake.st={true,"3.11","Track Edit","Other"};
  {
   // A drag on a popup of the host makes an Undo step during playback, a drag on the plugin's own graph does not count as one.
   auto popup=std::make_unique<AnalyzerOverlayInstance>(),graph=std::make_unique<AnalyzerOverlayInstance>();popup->hostBridge=&fake;
   for(auto* on:{popup.get(),graph.get()}){eq->onTouch({Touch::Down,mx,my,1000},ui,*on,1);eq->onTouch({Touch::Move,mx+30,my,2000},ui,*on,2);}
   const auto now=std::chrono::steady_clock::now();
   if(!popup->finger.writes(true,now)||graph->finger.writes(true,now))return 108;
  }
  instance.listOpened(1);instance.listSession.chosen();
  if(instance.takeNativePopupClose()||fake.closes!=1)return 106;
  fake.st={true,"3.11","Track Edit",""};
  instance.listOpened(1);instance.listSession.chosen();
  if(!instance.takeNativePopupClose()||fake.closes!=1)return 107;
  instance.hostBridge=nullptr;
 }
 return EXIT_SUCCESS;
}


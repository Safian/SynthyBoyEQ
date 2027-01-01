#pragma once
#include <SDKAdapter/DisplayTelemetry.h>
#include <SDKAdapter/NoteScale.h>
#include <SDKAdapter/AnalyzerScene.h>
#include <Interaction/Interaction.h>
#include <atomic>
#include <array>
#include <optional>

namespace synthyboy::mpc {
// The render and hit-test geometry are shared. Input is local canvas pixels.
// The graph area of every page: scale labels left and below, the meter box right. The outer edges of the picture carry no margin of their own,
// so the skin's spacing (generate-eq-skin.py EDGE) is the distance that is seen.
inline mpcui::PlotRect graphPlot(int w,int h,int column=0)noexcept{return {46,1,w-150-column,h-27};}
struct EQGraphGeometry {
 mpcui::PlotRect plot;
 mpcui::PlotRange range{-12,12};
 double high,low=20;   // the visible frequency window (zoom / pan) and the display range (+-dB) come from GraphView
 // A finger needs about 9 mm (Android accessibility help: touch targets of at least 48 dp); Key 61 has 8.5 px per mm. Two handles that
 // are this far apart share the space between them half and half.
 static constexpr float handleDistance=44;
 static constexpr int grColumnWidth=44;   // Dynamic page: the gain-reduction column (scale labels + LED bar) sits between the plot and the IN / OUT meters
 explicit EQGraphGeometry(int w,int h,double hz,double lo=20,double rangeDb=12,bool grColumn=false):plot(graphPlot(w,h,grColumn?grColumnWidth:0)),range{-rangeDb,rangeDb},high(hz),low(lo){}
 EQGraphGeometry(int w,int h,const DisplayTelemetry& d,bool grColumn=false):EQGraphGeometry(w,h,d.highHz,d.lowHz,d.view.rangeDb,grColumn){}
 bool visible(double hz)const noexcept{return hz>=low*.999&&hz<=high*1.001;}
 float x(double hz)const noexcept{return float(plot.x+std::clamp(std::log(hz/low)/std::log(high/low),0.,1.)*(plot.width-1));}
 float y(double db)const noexcept{return mpcui::dbToPlotRow(db,plot,range);}
 float markerX(double hz)const noexcept{return std::clamp(x(hz),float(plot.x+9),float(plot.x+plot.width-10));}
 float markerY(double db)const noexcept{return std::clamp(y(db),float(plot.y+9),float(plot.y+plot.height-10));}
 float qX(double hz)const noexcept{const float xx=markerX(hz);return xx+((xx+handleDistance+10<plot.x+plot.width)?handleDistance:-handleDistance);}
 float rangeX(double hz)const noexcept{return markerX(hz);}
 float rangeY(double db,double delta)const noexcept{
  const float base=markerY(db),end=markerY(db+delta);
  if(std::abs(end-base)>=handleDistance)return end;
  return base+((base+handleDistance<plot.y+plot.height-8&&delta<=0)||base-handleDistance<plot.y+8?handleDistance:-handleDistance);
 }
 bool inside(double xx,double yy)const noexcept{return high>low&&low>0&&mpcui::validPlot(plot,range)&&xx>=plot.x&&xx<plot.x+plot.width&&yy>=plot.y&&yy<plot.y+plot.height;}
 double frequency(double xx)const noexcept{return low*std::pow(high/low,std::clamp((xx-plot.x)/(plot.width-1),0.,1.));}
 double gain(double yy)const noexcept{return range.topDb-(range.topDb-range.bottomDb)*std::clamp((yy-plot.y)/(plot.height-1),0.,1.);}
};
enum class GraphAction {Select,Move,Q,Range,Add,ToggleStatic,ToggleDynamic,Reset,MoveSlot,MoveTo,MoveThreshold,ToggleSelect,Pan,SketchApply,ClearMeters,GrabPeak}; // MoveTo: a = absolute Hz (piano snap), b = gain delta; GrabPeak: a = touch Hz, b = touch dB
struct GraphEdit {
 GraphAction action=GraphAction::Select;
 std::size_t slot=0;
 double a=0,b=0; // Move: frequency ratio / gain delta; Q: ratio; Range: delta; Add: Hz/dB.
 unsigned generation=0;
 std::uint32_t band=0; // persistent id of the target band (BandConfig::id); 0 for commands without a target band
 std::uint32_t historyGroup=0; // zero for independent actions such as wheel edits
 // Takes a later step of the same drag into this edit. In a phase mode the engine needs up to 0.4 s for an edit; the steps that arrive in
 // the meantime must become one, or the band trails behind the finger.
 bool absorb(const GraphEdit& next)noexcept{
  if(!historyGroup||next.historyGroup!=historyGroup||next.action!=action||next.band!=band||next.generation!=generation)return false;
  switch(action){
   case GraphAction::Move:case GraphAction::MoveThreshold:a*=next.a;b+=next.b;return true;
   case GraphAction::MoveTo:a=next.a;b+=next.b;return true;
   case GraphAction::Q:a*=next.a;return true;
   case GraphAction::Range:a+=next.a;return true;
   default:return false;
  }
 }
};
// Physical frequency (Hz) and gain (dB) from the displayed viewport.
using GraphStroke=std::array<std::pair<float,float>,128>;
// Bounded single-overlay-producer / single-control-worker-consumer queue.
class GraphEditQueue {
 static constexpr unsigned capacity=128;
 std::array<GraphEdit,capacity> queue_{};
 // One stroke per activation. The producer owns this buffer until publishing
 // the command, and cannot reuse it until pop has copied the points.
 GraphStroke stroke_{};
 std::atomic<bool> strokeQueued_{false};
 std::atomic<unsigned> head_{0},tail_{0},generation_{1};
public:
 unsigned generation()const noexcept{return generation_.load(std::memory_order_acquire);}
 void invalidate()noexcept{generation_.fetch_add(1,std::memory_order_acq_rel);}
private:
 bool enqueue(GraphEdit e)noexcept{
  if(e.generation!=generation())return false;
  const auto h=head_.load(std::memory_order_relaxed),next=(h+1)%capacity;
  if(next==tail_.load(std::memory_order_acquire))return false;
  queue_[h]=e;head_.store(next,std::memory_order_release);return true;
 }
public:
 bool push(GraphEdit e)noexcept{return e.action!=GraphAction::SketchApply&&enqueue(e);}
 bool pushStroke(const GraphStroke& points,unsigned count,unsigned g)noexcept{
  if(count<2||count>points.size()||g!=generation()||strokeQueued_.load(std::memory_order_acquire))return false;
  stroke_=points;
  strokeQueued_.store(true,std::memory_order_relaxed);
  if(enqueue({GraphAction::SketchApply,0,double(count),0,g}))return true;
  strokeQueued_.store(false,std::memory_order_release);return false;
 }
 // Consumer: moves the queued steps that continue `e` into it.
 void absorbInto(GraphEdit& e)noexcept{
  for(auto t=tail_.load(std::memory_order_relaxed);t!=head_.load(std::memory_order_acquire)&&e.absorb(queue_[t]);){
   t=(t+1)%capacity;tail_.store(t,std::memory_order_release);
  }
 }
 bool pop(GraphEdit& e,GraphStroke* stroke=nullptr)noexcept{
  const auto t=tail_.load(std::memory_order_relaxed);
  if(t==head_.load(std::memory_order_acquire))return false;
  e=queue_[t];
  if(e.action==GraphAction::SketchApply){
   if(stroke)*stroke=stroke_;
   strokeQueued_.store(false,std::memory_order_release);
  }
  tail_.store((t+1)%capacity,std::memory_order_release);return true;
 }
};
class LiveGraphTouch {
 enum class Target {Empty,Band,Q,Range,Menu,Sketch,Pan};
 // Distinct across pages, including when a view is rebuilt mid-session.
 inline static std::atomic<std::uint32_t> nextHistoryGroup_{1};
 std::uint32_t historyGroup_=0;
 Target target_=Target::Empty;
 bool down_=false,moved_=false,heldMenu_=false;
 std::size_t slot_=0;
 std::uint32_t band_=0,menuBand_=0; // persistent id of the touched band, and of the band whose menu is open
 double startX_=0,startY_=0,lastX_=0,lastY_=0,startMs_=0,tapMs_=-1000,tapX_=0,tapY_=0;
 unsigned generation_=0;
 double grabDx_=0;
 bool justAdded_=false;
 std::array<std::pair<float,float>,128> sketch_{};unsigned sketchN_=0;bool sketchReady_=false;
 std::optional<GraphEdit> deferred_;
 int menu_=-1,menuOption_=-1;
 static constexpr double slop=5,tapRadius=24;
 static bool near(double x,double y,double a,double b,double r)noexcept{return std::hypot(x-a,y-b)<=r;}
public:
 static constexpr double bandRadius=36,handleRadius=30;   // reach of a finger; the nearest centre wins
 static constexpr double directRadius=10;                 // the drawn half size of a handle: on it the handle wins over a band under it
 bool dynamicPage=false;   // Dynamic page: a drag of a dynamic band moves frequency and threshold
 enum class Event {Down,Move,Up};
 // Sketch stroke in plot pixels (canvas coordinates); `takeSketch` hands a finished stroke over once.
 unsigned sketchPoints()const noexcept{return sketchN_;}
 std::pair<float,float> sketchPoint(unsigned i)const noexcept{return sketch_[i<sketchN_?i:0];}
 bool takeSketch()noexcept{const bool r=sketchReady_;sketchReady_=false;return r;}
 void clearSketch()noexcept{sketchN_=0;sketchReady_=false;}
 void addSketch(double x,double y)noexcept{
  if(sketchN_>0&&std::hypot(x-sketch_[sketchN_-1].first,y-sketch_[sketchN_-1].second)<3)return;
  if(sketchN_<sketch_.size())sketch_[sketchN_++]={float(x),float(y)};
 }
 bool fingerDown()const noexcept{return down_;}
 int menu()const noexcept{return menu_;}
 void cancel()noexcept{sketchN_=0;sketchReady_=false;justAdded_=false;down_=false;moved_=false;heldMenu_=false;menu_=-1;menuOption_=-1;tapMs_=-1000;deferred_.reset();}
 // Called using the controller's monotonic clock, not the evdev time origin.
 bool syncGeneration(unsigned g)noexcept{
  if(generation_==g)return false;
  const bool changed=menu_>=0;cancel();generation_=g;return changed;
 }
 template<class Send> bool flush(unsigned g,Send send){
  syncGeneration(g);
  if(deferred_&&send(*deferred_))deferred_.reset();
  return !deferred_;
 }
 bool hold()noexcept{
  if(!down_||moved_||target_!=Target::Band||heldMenu_)return false;
  heldMenu_=true;menu_=int(slot_);menuBand_=band_;return true;
 }
 void abandonCapture()noexcept{down_=false;heldMenu_=false;}
 static constexpr int menuX=56,menuY=8,menuW=152,menuH=64,menuOptions=4;
 template<class Send> bool event(Event ev,double x,double y,double now,const EQGraphGeometry& geo,const DisplayTelemetry& d,unsigned generation,Send send){
  if(!flush(generation,send))return false;
  if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(now)||!d.eqValid){cancel();return false;}
  if(ev==Event::Down){
   down_=false;moved_=false;heldMenu_=false;
   if(!geo.inside(x,y)){cancel();return false;}
   down_=true;startX_=lastX_=x;startY_=lastY_=y;startMs_=now;
   generation_=generation;
   if(menu_>=0){
    slot_=std::size_t(menu_);band_=menuBand_;menu_=-1;menuOption_=-1;target_=Target::Menu;
    if(x>=menuX&&x<menuX+menuOptions*menuW&&y>=menuY&&y<menuY+menuH){
     menuOption_=int((x-menuX)/menuW);
    }
    return true;
   }
   const auto active=std::min(d.dynamicSlot,d.bands.size()-1);
   const auto& selected=d.bands[active];target_=Target::Empty;
   justAdded_=false;
   if(d.view.sketch){target_=Target::Sketch;sketchN_=0;sketchReady_=false;addSketch(x,y);return true;}
   // A direct hit on a drawn handle takes priority over an overlapping
   // marker. Around the controls, use the nearest center.
   double best=bandRadius;
   if(selected.present&&(selected.enabled||selected.dynamic)&&selected.frequency>0&&geo.visible(selected.frequency)){
    const auto handle=[&](double xx,double yy,Target target){
     const double distance=std::hypot(x-xx,y-yy);
     if(distance<=handleRadius&&distance<best){best=distance;slot_=active;band_=selected.id;target_=target;}
    };
    if(selected.hasQ(dynamicPage))handle(geo.qX(selected.frequency),geo.markerY(selected.markerDb),Target::Q);
    if(selected.dynamic)handle(geo.rangeX(selected.frequency),geo.rangeY(selected.markerDb,selected.rangeDb),Target::Range);
   }
   const bool directHandle=target_!=Target::Empty&&best<=directRadius;
   for(std::size_t i=0;!directHandle&&i<d.bands.size();++i){
    const auto& b=d.bands[i];
    if(!b.present||b.frequency<=0||!geo.visible(b.frequency)||(i!=active&&!b.enabled&&!b.dynamic))continue;
    const auto distance=std::hypot(x-geo.markerX(b.frequency),y-geo.markerY(b.markerDb));
    if(distance<best||(distance==best&&i==active)){best=distance;slot_=i;band_=b.id;target_=Target::Band;}
   }
   if(target_==Target::Band||target_==Target::Q||target_==Target::Range){
    do{historyGroup_=nextHistoryGroup_.fetch_add(1,std::memory_order_relaxed);}while(!historyGroup_);
   }
   if(target_==Target::Band){
    grabDx_=geo.markerX(d.bands[slot_].frequency)-x;
    const bool inSet=slot_<32&&((d.view.selected>>slot_)&1u);
    if(d.view.multi){
     // Multi-select: a touch on a band outside the set adds it; a tap on a band inside the set removes it again (on release).
     if(!inSet){if(!send(GraphEdit{GraphAction::ToggleSelect,slot_,0,0,generation_,band_})){cancel();return false;}justAdded_=true;}
    }else if(!send(GraphEdit{GraphAction::Select,slot_,0,0,generation_,band_})){cancel();return false;}
   }
   if(target_==Target::Empty&&d.view.zoom>1)target_=Target::Pan;
   if(target_!=Target::Empty&&target_!=Target::Pan)tapMs_=-1000;
   return true;
  }
  if(!down_)return false;
  if(generation_!=generation){cancel();return false;}
  moved_=moved_||!near(x,y,startX_,startY_,slop);
  if(target_==Target::Sketch){
   if(geo.inside(x,y))addSketch(x,y);
   if(ev==Event::Up){down_=false;sketchReady_=sketchN_>=2;}
   return true;
  }
  if(target_==Target::Pan&&moved_){
   const double dx=x-lastX_;
   if(dx!=0){
    const GraphEdit edit{GraphAction::Pan,0,-dx/std::max(1,geo.plot.width),0,generation_};
    if(send(edit)){lastX_=x;lastY_=y;}
    else if(ev==Event::Up)deferred_=edit;
   }
  }
  if(heldMenu_){
   if(moved_){cancel();return true;}
   if(ev==Event::Up){down_=false;heldMenu_=false;}
   return true;
  }
  if(target_==Target::Q&&!d.bands[slot_].hasQ(dynamicPage)){cancel();return true;}
  if(moved_&&(target_==Target::Band||target_==Target::Q||target_==Target::Range)){
   auto action=target_==Target::Band?GraphAction::Move:target_==Target::Q?GraphAction::Q:GraphAction::Range;
   const bool thresholdDrag=dynamicPage&&target_==Target::Band&&d.bands[std::min(slot_,d.bands.size()-1)].dynamic;
   const bool snap=d.view.piano&&target_==Target::Band&&!thresholdDrag;
   double dx=x-lastX_,dy=y-lastY_;
   // Clamp input to the graph: dragging outside cannot produce unbounded values.
   auto ratio=geo.frequency(x)/geo.frequency(lastX_);
   auto gain=geo.gain(y)-geo.gain(lastY_);
   if(action==GraphAction::Q){ratio=std::pow(2.,std::clamp(dx,-200.,200.)/64);gain=0;}
   if(action==GraphAction::Range)ratio=gain;
   if((action==GraphAction::Q&&dx!=0)||(action==GraphAction::Range&&dy!=0)||(action==GraphAction::Move&&(dx!=0||dy!=0))){
    GraphEdit edit{action,slot_,ratio,gain,generation_,band_,historyGroup_};
    if(thresholdDrag)edit.action=GraphAction::MoveThreshold;
    else if(snap&&dx!=0){
     // Piano snap: the absolute target under the finger, snapped to a note; independent of how far the band was before.
     const auto hz=geo.frequency(std::clamp(x+grabDx_,double(geo.plot.x),double(geo.plot.x+geo.plot.width-1)));
     const auto note=snapToScale(hz,d.view.scaleMask);   // nearest note of the chosen scale (every semitone when Off)
     edit.action=GraphAction::MoveTo;edit.a=note?*note:hz;
    }
    if(send(edit)){lastX_=x;lastY_=y;}
    else if(ev==Event::Up)deferred_=edit;
   }
  }
  if(ev==Event::Up){
   down_=false;
   if(!moved_&&target_==Target::Band&&d.view.multi&&!justAdded_&&slot_<32&&((d.view.selected>>slot_)&1u)){
    const GraphEdit edit{GraphAction::ToggleSelect,slot_,0,0,generation_,band_};
    if(!send(edit))deferred_=edit;
   }else if(!moved_&&target_==Target::Menu&&menuOption_>=0&&now-startMs_<500){
    const GraphEdit edit{menuOption_==0?GraphAction::ToggleStatic:menuOption_==1?GraphAction::ToggleDynamic:menuOption_==2?GraphAction::Reset:GraphAction::MoveSlot,slot_,0,0,generation_,band_};
    if(menuOption_!=1||dsp::dynamicType(d.bands[slot_].type)){if(!send(edit))deferred_=edit;}
    menuOption_=-1;
   }else if(!moved_&&target_==Target::Band&&now-startMs_>=500){menu_=int(slot_);menuBand_=band_;}
   else if(!moved_&&target_==Target::Empty&&now-startMs_>=500&&d.view.spectrum){
    const GraphEdit edit{GraphAction::GrabPeak,0,geo.frequency(x),geo.gain(y),generation_};
    if(!send(edit))deferred_=edit;
    tapMs_=-1000;
   }else if(!moved_&&target_==Target::Empty&&now-startMs_<500){
    if(now>=tapMs_&&now-tapMs_<=320&&near(x,y,tapX_,tapY_,tapRadius)){
     const GraphEdit edit{GraphAction::Add,0,geo.frequency(x),geo.gain(y),generation_};
     if(!send(edit))deferred_=edit;
     tapMs_=-1000;
    }else{tapMs_=now;tapX_=x;tapY_=y;}
   }else tapMs_=-1000;   // a drag on empty space edits nothing: a missed handle must not add a band
  }
  return true;
 }
};
}

#pragma once
#include <SDKAdapter/GraphInteraction.h>
#include <limits>
namespace synthyboy::mpc {

// Upright UI pixels. The shell supplies the actual plot bounds and routes
// only touches starting inside this region. Native controls remain native.
struct GraphBounds {
 double x,y,width,height;
 bool valid()const noexcept{
  return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&width>1&&height>1;
 }
};
class GraphTouch {
public:
 enum class Mode {Edit,MultiSelect,Sketch,Pan};
 enum class Event {Down,Move,Up,Cancel};
 enum class Result {Ignored,Handled,Committed,Rejected};
private:
 GraphViewport& view_;
 GraphSelection& selection_;
 Sketch& sketch_;
 Mode mode_=Mode::Edit;
 bool snap_=false,active_=false,drag_=false;
 double startX_=0,startY_=0,lastX_=0;
 GraphBounds rect_{};
 static bool inside(GraphBounds r,double x,double y)noexcept{
  return r.valid()&&std::isfinite(x)&&std::isfinite(y)&&x>=r.x&&y>=r.y&&x<=r.x+r.width&&y<=r.y+r.height;
 }
 static double norm(double p,double start,double extent)noexcept{return std::clamp((p-start)/extent,0.,1.);}
 std::optional<std::size_t> hit(const plugin::PresetManager& m,double x,double y)const noexcept{
  double best=24.*24.;std::optional<std::size_t> slot;
  const auto& bands=m.state().bands;
  for(std::size_t i=0;i<bands.size();++i)if(bands[i]){
   auto px=view_.position(bands[i]->frequency);
   const double py=.5*(1-bands[i]->gain/view_.range());
   if(!px||py<0||py>1)continue;
   const double dx=x-(rect_.x+*px*rect_.width),dy=y-(rect_.y+py*rect_.height);
   const double distance=dx*dx+dy*dy;
   if(distance<=best){best=distance;slot=i;}
  }
  return slot;
 }
public:
 GraphTouch(GraphViewport& view,GraphSelection& selection,Sketch& sketch)noexcept:view_(view),selection_(selection),sketch_(sketch){}
 void cancel()noexcept{active_=false;drag_=false;}
 void setMode(Mode m)noexcept{cancel();mode_=m;}
 void setPianoSnap(bool enabled)noexcept{cancel();snap_=enabled;}
 bool zoom(double anchor,double factor)noexcept{cancel();return view_.zoom(anchor,factor);}
 // Call on preset replacement, tab exit, or lost input ownership.
 void invalidate()noexcept{cancel();selection_.invalidate();sketch_.clear();}
 Result dispatch(plugin::PresetManager& manager,double fs,GraphBounds bounds,Event event,double x,double y,bool stopped=false){
  if(event==Event::Cancel){cancel();return Result::Handled;}
  if(event==Event::Down){
   cancel();
   if(!inside(bounds,x,y))return Result::Ignored;
   rect_=bounds;active_=true;startX_=lastX_=x;startY_=y;
   if(mode_==Mode::Sketch){
    return sketch_.append(view_,norm(x,rect_.x,rect_.width),norm(y,rect_.y,rect_.height))?Result::Handled:Result::Rejected;
   }
   if(mode_==Mode::Pan)return Result::Handled;
   auto slot=hit(manager,x,y);
   if(!slot){if(mode_==Mode::Edit)selection_.clear();return Result::Handled;}
   if(mode_==Mode::MultiSelect){selection_.select(manager,*slot,true);return Result::Handled;}
   if(!selection_.contains(*slot))selection_.select(manager,*slot);
   drag_=true;return Result::Handled;
  }
  if(!active_)return Result::Ignored;
  if(!std::isfinite(x)||!std::isfinite(y)){cancel();return Result::Rejected;}
  const double u=norm(x,rect_.x,rect_.width),v=norm(y,rect_.y,rect_.height);
  if(mode_==Mode::Pan){
   const bool ok=view_.pan((lastX_-x)/rect_.width);lastX_=x;
   if(event==Event::Up)cancel();
   return ok?Result::Handled:Result::Rejected;
  }
  if(mode_==Mode::Sketch){
   const bool ok=sketch_.append(view_,u,v);
   if(event==Event::Up)cancel();
   return ok?Result::Handled:Result::Rejected;
  }
  // One transaction per completed drag avoids flooding history and queues.
  if(event==Event::Move)return Result::Handled;
  const bool wasDrag=drag_;cancel();
  if(!wasDrag||std::hypot(x-startX_,y-startY_)<2)return Result::Handled;
  auto f0=view_.frequency(norm(startX_,rect_.x,rect_.width)),f1=view_.frequency(u);
  auto g0=view_.gain(norm(startY_,rect_.y,rect_.height)),g1=view_.gain(v);
  if(!f0||!f1||!g0||!g1)return Result::Rejected;
  return selection_.adjust(manager,fs,*f1 / *f0,*g1-*g0,snap_,stopped)?Result::Committed:Result::Rejected;
 }
 // Duck-typed adapter for the audited upstream TouchEvent API. No upstream
 // headers are copied. The shell retains input ownership and lifecycle.
 template<class Touch>
 Result upstream(plugin::PresetManager& manager,double fs,GraphBounds bounds,const Touch& ev,bool stopped=false){
  switch(ev.kind){
   case Touch::Down:return dispatch(manager,fs,bounds,Event::Down,ev.x,ev.y,stopped);
   case Touch::Move:return dispatch(manager,fs,bounds,Event::Move,ev.x,ev.y,stopped);
   case Touch::Up:return dispatch(manager,fs,bounds,Event::Up,ev.x,ev.y,stopped);
   default:cancel();return Result::Rejected;
  }
 }
};
}

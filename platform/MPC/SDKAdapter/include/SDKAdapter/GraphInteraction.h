#pragma once
#include <SDKAdapter/EQActions.h>
#include <EQMatch/EQMatch.h>
#include <algorithm>
#include <bitset>
#include <vector>

namespace synthyboy::mpc {
// Control-side viewport; independent of the DSP state and renderer.
class GraphViewport {
 double min_,max_,low_,high_,range_=12;
public:
 GraphViewport(double low,double high):min_(low),max_(high),low_(low),high_(high){
  if(!std::isfinite(low)||!std::isfinite(high)||low<=0||high<=low)throw std::invalid_argument("viewport");
 }
 double low()const noexcept{return low_;}
 double high()const noexcept{return high_;}
 double range()const noexcept{return range_;}
 std::optional<double> frequency(double x)const noexcept{return dsp::frequencyAt(x,low_,high_);}
 std::optional<double> position(double f)const noexcept{return dsp::frequencyPosition(f,low_,high_);}
 std::optional<double> gain(double y)const noexcept{
  if(!std::isfinite(y)||y<0||y>1)return {};
  return range_*(1-2*y);
 }
 bool setRange(double db)noexcept{
  if(db!=3&&db!=6&&db!=12&&db!=18&&db!=30)return false;
  range_=db;return true;
 }
 bool zoom(double anchor,double factor)noexcept{
  if(!std::isfinite(anchor)||anchor<0||anchor>1||!std::isfinite(factor)||factor<=0)return false;
  const double a=std::log(min_),b=std::log(max_),l=std::log(low_),h=std::log(high_);
  const double span=std::clamp((h-l)/factor,std::min(b-a,std::log(2.)/12),b-a);
  const double start=std::clamp(l+anchor*(h-l)-anchor*span,a,std::max(a,b-span));
  low_=std::max(min_,std::exp(start));high_=std::min(max_,std::exp(start+span));return true;
 }
 bool pan(double fraction)noexcept{
  if(!std::isfinite(fraction))return false;
  const double a=std::log(min_),b=std::log(max_),l=std::log(low_),span=std::min(b-a,std::log(high_)-l);
  const double start=std::clamp(l+fraction*span,a,std::max(a,b-span));
  low_=std::max(min_,std::exp(start));high_=std::min(max_,std::exp(start+span));return true;
 }
 void reset()noexcept{low_=min_;high_=max_;range_=12;}
};

class GraphSelection {
 using Manager=plugin::PresetManager;
 dsp::BandSelection model_;
public:
 // The one canonical selection model; SelectedBand and Q-Link bind to it.
 dsp::BandSelection& model()noexcept{return model_;}
 const dsp::BandSelection& model()const noexcept{return model_;}
 bool select(const Manager& m,std::size_t slot,bool multi=false)noexcept{
  return multi?model_.toggle(m.state().bands,slot):model_.select(m.state().bands,slot);
 }
 void clear()noexcept{model_.clear();}
 // Bank replaced wholesale (recall, sketch): drops selection and slot references.
 void invalidate()noexcept{model_.invalidateAll();}
 bool contains(std::size_t slot)const noexcept{return model_.contains(slot);}
 void reconcile(const Manager& m)noexcept{model_.reconcile(m.state().bands);}
 // Edits are atomic. Dynamic bands follow their corresponding frequency.
 bool adjust(Manager& m,double fs,double ratio,double delta,bool snap=false,bool stopped=false){
  reconcile(m);if(model_.empty())return false;
  auto next=m.state();dsp::BandEditor editor(fs);
  if(!editor.replace(next.bands))return false;
  bool multi=false;
  for(std::size_t i=0;i<model_.capacity;++i)if(model_.contains(i)){
   if(!editor.select(i,multi))return false;multi=true;
  }
  if(!editor.adjustSelected(ratio,delta))return false;
  next.bands=editor.state();
  for(std::size_t i=0;i<model_.capacity;++i)if(model_.contains(i)){
   auto& b=*next.bands[i];
   if(snap){auto f=dsp::pianoSnap(b.frequency);if(!f)return false;b.frequency=*f;}
   if(next.dynamics[i])next.dynamics[i]->frequency=b.frequency;
  }
  if(!dsp::validBandState(fs,next.bands))return false;
  return stopped?m.commit(next):m.commitLive(next);
 }
};

// The existing EQMatch fitter runs off audio thread. Points use the viewport
// shown when they were drawn.
class Sketch {
 std::vector<dsp::MatchPoint> points_;
public:
 static constexpr std::size_t maxPoints=128;
 bool append(const GraphViewport& view,double x,double y){
  auto f=view.frequency(x),g=view.gain(y);if(!f||!g)return false;
  return appendPoint(*f,*g);
 }
 // presentDb: the level of the present curve there; the fit gives the difference.
 bool appendPoint(double frequency,double gainDb,double presentDb=0){
  if(!(frequency>0)||!std::isfinite(frequency)||!std::isfinite(gainDb)||!std::isfinite(presentDb))return false;
  auto it=std::lower_bound(points_.begin(),points_.end(),frequency,
   [](const auto& p,double v){return p.frequency<v;});
  if(it!=points_.end()&&it->frequency==frequency){it->referenceDb=gainDb;return true;}
  if(points_.size()>=maxPoints)return false;
  points_.insert(it,{frequency,presentDb,gainDb});return true;
 }
 void clear()noexcept{points_.clear();}
 std::optional<dsp::MatchResult> fit(double fs,std::size_t maxBands)const{
  return dsp::matchEQ(fs,points_,maxBands);
 }
 template<class StopRequested> std::optional<dsp::MatchResult> fit(double fs,std::size_t maxBands,StopRequested stopRequested)const{
  return dsp::matchEQ(fs,points_,maxBands,1.,stopRequested);
 }
 // Deliberate replacement only. Do not silently erase dynamic bands.
 // Replacing the bank invalidates selection and slot references on success.
 static bool apply(plugin::PresetManager& m,const dsp::MatchResult& result,GraphSelection& selection,bool stopped=false){
  if(!apply(m,result,stopped))return false;
  selection.invalidate();return true;
 }
 static bool apply(plugin::PresetManager& m,const dsp::MatchResult& result,bool stopped=false){
  auto next=m.state();
  if(result.bands.size()>next.bands.size())return false;
  for(const auto& d:next.dynamics)if(d)return false;
  next.bands={};
  for(std::size_t i=0;i<result.bands.size();++i)next.bands[i]=result.bands[i];
  return stopped?m.commit(next):m.commitLive(next);
 }
};
}

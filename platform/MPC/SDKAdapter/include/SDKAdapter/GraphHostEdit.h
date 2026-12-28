#pragma once
#include <SDKAdapter/BandBinding.h>
#include <SDKAdapter/HostBank.h>
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/NoteScale.h>
#include <SDKAdapter/LiveGraphTouch.h>
#include <Interaction/Selection.h>
#include <limits>

namespace synthyboy::mpc {
using GraphStaticValues=std::array<BandBinding::NormalizedBand,dsp::eq_parameters::capacity>;
// An edit targets a band by its persistent id (BandConfig::id), not by the slot it had when the touch began:
// follow the band to the slot it holds now. Only Add may target a slot without a persistent id.
inline std::optional<GraphEdit> resolveGraphEdit(GraphEdit edit,const dsp::BandState& bands)noexcept{
 if(edit.action==GraphAction::Add)return edit;
 if(edit.band==0)return {};
 for(std::size_t s=0;s<bands.size();++s)if(bands[s]&&bands[s]->id==edit.band){edit.slot=s;return edit;}
 return {};
}
// A moved band takes its persistent id along: applyValues seeds each slot from the band it held before, so the
// ids of the two slots are exchanged here. `slot` is the slot stageGraphEdit returned (the destination).
inline void carryMovedIds(dsp::BandState& next,const dsp::BandState& before,const GraphEdit& edit,std::size_t slot)noexcept{
 if(edit.action!=GraphAction::MoveSlot||edit.slot>=next.size()||slot>=next.size())return;
 if(next[slot])next[slot]->id=before[edit.slot]?before[edit.slot]->id:0;
 if(next[edit.slot])next[edit.slot]->id=before[slot]?before[slot]->id:0;
}
// Undo and redo of a move put the band back into its other slot: the slot that holds the selected band afterwards.
inline std::size_t followedSlot(const dsp::BandState& before,const dsp::BandState& after,std::size_t slot)noexcept{
 if(slot>=before.size()||!before[slot]||before[slot]->id==0||(after[slot]&&after[slot]->id==before[slot]->id))return slot;
 for(std::size_t s=0;s<after.size();++s)if(after[s]&&after[s]->id==before[slot]->id)return s;
 return slot;
}
// New bands (Add, Duplicate, Split) take the selection along. Undo gives it back to the band it came from, Redo to the new band again.
class NewBands {
 struct Entry {std::uint32_t id=0,from=0;};
 std::array<Entry,64> entries_{};   // the last ones; an older step keeps the slot selected
 std::size_t next_=0;
 static std::optional<std::size_t> slotOf(const dsp::BandState& bands,std::uint32_t id)noexcept{
  if(id)for(std::size_t s=0;s<bands.size();++s)if(bands[s]&&bands[s]->id==id)return s;
  return {};
 }
public:
 // `bands`: the accepted bank with the new band in `slot`; `from`: the id of the band selected before.
 void added(const dsp::BandState& bands,std::size_t slot,std::uint32_t from)noexcept{
  if(slot>=bands.size()||!bands[slot]||bands[slot]->id==0||bands[slot]->id==from)return;
  entries_[next_]={bands[slot]->id,from};next_=(next_+1)%entries_.size();
 }
 // The slot to select after an Undo or a Redo that led from `before` to `after`.
 std::size_t selected(const dsp::BandState& before,const dsp::BandState& after,std::size_t slot,bool undo)const noexcept{
  for(const auto& e:entries_)if(e.id){
   const auto was=slotOf(before,e.id),is=slotOf(after,e.id);
   if(!undo&&!was&&is)return *is;
   if(undo&&was&&!is&&*was==slot)if(const auto back=slotOf(after,e.from))return *back;
  }
  return followedSlot(before,after,slot);
 }
};
// The group of Multi after a step through the history: its bands that are still there. The selected band joins only an empty group.
inline void reselectGroup(dsp::BandSelection& selection,const dsp::BandSelection::Bits& group,const dsp::BandState& before,const dsp::BandState& after,std::size_t primary)noexcept{
 selection.clear();
 for(std::size_t s=0;s<before.size();++s)if(group[s]&&before[s]&&before[s]->id)
  for(std::size_t to=0;to<after.size();++to)if(after[to]&&after[to]->id==before[s]->id)selection.select(after,to,true);
 if(selection.empty()||selection.contains(primary))selection.select(after,primary,true);
}
// A move between equal-valued bands still swaps their identities. Reset of a
// factory-valued band must also retire its id before any queued drag arrives.
inline bool graphIdentityChange(GraphAction action)noexcept{
 return action==GraphAction::Add||action==GraphAction::Reset||action==GraphAction::MoveSlot;
}
// What a vertical drag of 1 dB changes in a band of this type: `perDb` is added to the field, or for a cut the Q is multiplied, because the
// level at its corner is proportional to Q. Nothing where the type has no level to drag.
struct VerticalDrag {plugin::BandParameter field;double perDb;bool ratio;};
inline std::optional<VerticalDrag> verticalDrag(const dsp::BandConfig& band,double gainScale)noexcept{
 using Type=dsp::FilterType;using Field=plugin::BandParameter;
 switch(band.type){
  case Type::LowCut:case Type::HighCut:if(!dsp::usesQ(band))return {};return VerticalDrag{Field::Q,std::log(10.)/20.,true};
  // The marker is at the shelf midpoint, where the response is half the scaled gain in dB.
  case Type::LowShelf:case Type::HighShelf:if(gainScale==0)return {};return VerticalDrag{Field::Gain,200./gainScale,false};
  case Type::Bell:if(gainScale==0)return {};return VerticalDrag{Field::Gain,100./gainScale,false};
  case Type::TiltShelf:return VerticalDrag{Field::Gain,1.,false};
  default:return {};
 }
}
// Stage against accepted host values. No engine/host calls: worker commits the
// complete staged transaction before publishing its stable host parameters.
inline std::optional<std::size_t> stageGraphEdit(const GraphEdit& edit,GraphStaticValues& bands,DynamicHostValues& dynamics,const HostBank* accepted=nullptr,const dsp::BandConfig* applied=nullptr,double gainScale=dsp::eq_parameters::scaleDefault){
 using Field=plugin::BandParameter;
 using Registry=plugin::ParameterRegistry;
 constexpr auto enabled=std::size_t(Field::Enabled);
 if(edit.slot>=bands.size()||!std::isfinite(edit.a)||!std::isfinite(edit.b))return {};
 auto slot=edit.slot;
 if(edit.action==GraphAction::Select)return slot;
 if(edit.action==GraphAction::MoveSlot){
  // The whole slot (static and dynamic host values) goes to the next slot, or swaps with it. The caller moves the
  // persistent ids along (carryMovedIds); host automation stays on the slots.
  const auto to=(slot+1)%bands.size();
  if(to==slot)return {};
  std::swap(bands[slot],bands[to]);std::swap(dynamics[slot],dynamics[to]);return to;
 }
 // The factory band of a slot is its logical one (SlotDefaults.h); an added band is a bell wherever the slot's own type differs.
 const auto factoryOf=[&](std::size_t s,const dsp::BandConfig& config)->std::optional<BandBinding::NormalizedBand>{
  BandBinding::NormalizedBand f{};
  for(std::size_t i=0;i<f.size();++i){auto n=BandBinding::read(config,plugin::bandFields[i].field);if(!n)return {};f[i]=float(*n);}
  return f;
 };
 std::array<float,dynamicFieldCount> dynamicFactory{};
 const auto defaultConfig=pageHostDefaults();
 for(std::size_t i=0;i<dynamicFactory.size();++i){
  const auto& f=pageHostFields[i];auto n=PageBinding::readConfig(defaultConfig,f.owner,f.key,0);if(!n)return {};
  dynamicFactory[i]=float(*n);
 }
 if(edit.action==GraphAction::Add){
  // A bypassed, edited band is not vacant. Only reuse factory-reset slots.
  if(accepted){
   const auto vacant=hostFirstVacant(*accepted);if(!vacant)return {};
   slot=*vacant;
  }else for(slot=0;slot<bands.size();++slot){const auto f=factoryOf(slot,slotDefaultBand(slot));if(!f)return {};if(bands[slot]==*f&&dynamics[slot]==dynamicFactory)break;}
  if(slot==bands.size())return {};
 }
 auto band=bands[slot];auto dyn=dynamics[slot];
 auto numeric=[&](Field field,double amount,bool multiply){
  auto idx=std::size_t(field);
  auto lo=Registry::fromNormalized(field,0),hi=Registry::fromNormalized(field,1),old=Registry::fromNormalized(field,band[idx]);
  if(!lo||!hi||!old)return false;
  auto value=std::clamp(multiply?*old*amount:*old+amount,*lo,*hi);
  auto result=Registry::toNormalized(field,value);if(!result)return false;
  band[idx]=float(*result);return true;
 };
 const auto vertical=[&]{
  if(edit.b==0)return true;
  const auto decoded=applied?std::optional<dsp::BandConfig>{}:BandBinding::edit({},Field::Type,band[std::size_t(Field::Type)]);
  if(!applied&&!decoded)return false;
  const auto drag=verticalDrag(applied?*applied:*decoded,gainScale);
  return !drag||numeric(drag->field,drag->ratio?std::exp(edit.b*drag->perDb):edit.b*drag->perDb,drag->ratio);
 };
 switch(edit.action){
  case GraphAction::Move:
   if(edit.a<=0||!numeric(Field::Frequency,edit.a,true)||!vertical())return {};
   band[enabled]=1;   // dragging a bypassed band switches it on: its gain and curve are only drawn and heard while it is on
   break;
  case GraphAction::MoveTo:{
   auto lo=Registry::fromNormalized(Field::Frequency,0),hi=Registry::fromNormalized(Field::Frequency,1);
   if(!lo||!hi||edit.a<=0)return {};
   auto f=Registry::toNormalized(Field::Frequency,std::clamp(edit.a,*lo,*hi));
   if(!f||!vertical())return {};
   band[std::size_t(Field::Frequency)]=float(*f);band[enabled]=1;break;   // a drag switches a bypassed band on
  }
  case GraphAction::MoveThreshold:
   if(edit.a<=0||!numeric(Field::Frequency,edit.a,true))return {};
   if(dyn[6]>=.5f)dyn[0]=float(std::clamp(double(dyn[0])+edit.b/(dsp::dynamics_parameters::thresholdMax-dsp::dynamics_parameters::thresholdMin),0.,1.));
   break;
  case GraphAction::Q:if(edit.a<=0||!numeric(Field::Q,edit.a,true))return {};break;
  case GraphAction::Range:
   if(dyn[6]<.5f)return {};
   dyn[1]=float(std::clamp(double(dyn[1])+edit.a/(dsp::dynamic_parameters::rangeMax-dsp::dynamic_parameters::rangeMin),0.,1.));break;
  case GraphAction::Add:{
   auto lo=Registry::fromNormalized(Field::Frequency,0),hi=Registry::fromNormalized(Field::Frequency,1);
   auto gl=Registry::fromNormalized(Field::Gain,0),gh=Registry::fromNormalized(Field::Gain,1);
   if(!lo||!hi||!gl||!gh)return {};
   auto f=Registry::toNormalized(Field::Frequency,std::clamp(edit.a,*lo,*hi));
   auto g=Registry::toNormalized(Field::Gain,std::clamp(edit.b,*gl,*gh));if(!f||!g)return {};
   dsp::BandConfig bell;bell.enabled=false;const auto bellFactory=factoryOf(slot,bell);if(!bellFactory)return {};
   band=*bellFactory;dyn=dynamicFactory;band[std::size_t(Field::Frequency)]=float(*f);band[std::size_t(Field::Gain)]=float(*g);band[enabled]=1;break;
  }
  case GraphAction::ToggleStatic:band[enabled]=band[enabled]>=.5f?0:1;break;
  case GraphAction::ToggleDynamic:dyn[6]=dyn[6]>=.5f?0:1;break;
  case GraphAction::Reset:{const auto f=factoryOf(slot,slotDefaultBand(slot));if(!f)return {};band=*f;dyn=dynamicFactory;break;}
  default:return {};
 }
 bands[slot]=band;dynamics[slot]=dyn;return slot;
}
// The part of a group's edit that every member can follow: the whole group stops when its first band reaches a limit, so the bands keep
// their distances. With piano snap the group stops on the last note that all of them can reach.
template<class Member>
inline GraphEdit limitGroupEdit(GraphEdit edit,Member&& member,const GraphStaticValues& last,const DynamicHostValues& dynamics,const dsp::BandState& applied,
                                double gainScale,std::uint16_t scaleMask){
 using Registry=plugin::ParameterRegistry;using Field=plugin::BandParameter;
 constexpr auto field=Field::Frequency;constexpr auto fi=std::size_t(field);
 if(edit.slot>=last.size()||!(edit.a>0)||!std::isfinite(edit.a)||!std::isfinite(edit.b))return edit;
 const auto lowest=Registry::fromNormalized(field,0),highest=Registry::fromNormalized(field,1);
 if(!lowest||!highest)return edit;
 const auto hz=[&](std::size_t s){return Registry::fromNormalized(field,last[s][fi]).value_or(0.);};
 double minRatio=0,maxRatio=std::numeric_limits<double>::infinity(),minDb=-maxRatio,maxDb=maxRatio;
 for(std::size_t s=0;s<last.size();++s){
  const double f=member(s)?hz(s):0;
  if(f<=0)continue;
  minRatio=std::max(minRatio,*lowest/f);maxRatio=std::min(maxRatio,*highest/f);
  if(edit.action==GraphAction::MoveThreshold){
   using namespace dsp::dynamics_parameters;
   if(dynamics[s][6]>=.5f){minDb=std::max(minDb,-double(dynamics[s][0])*(thresholdMax-thresholdMin));maxDb=std::min(maxDb,(1-double(dynamics[s][0]))*(thresholdMax-thresholdMin));}
  }else if(const auto drag=applied[s]?verticalDrag(*applied[s],gainScale):std::nullopt){
   const auto lo=Registry::fromNormalized(drag->field,0),hi=Registry::fromNormalized(drag->field,1),now=Registry::fromNormalized(drag->field,last[s][std::size_t(drag->field)]);
   if(!lo||!hi||!now)continue;
   const double a=(drag->ratio?std::log(*lo/ *now):*lo-*now)/drag->perDb,b=(drag->ratio?std::log(*hi/ *now):*hi-*now)/drag->perDb;
   minDb=std::max(minDb,std::min(a,b));maxDb=std::min(maxDb,std::max(a,b));
  }
 }
 // No change is always possible: rounding of the stored values must not push a band that stands at its limit.
 minRatio=std::min(minRatio,1.);maxRatio=std::max(maxRatio,1.);
 edit.b=std::clamp(edit.b,std::min(minDb,0.),std::max(maxDb,0.));
 if(edit.action!=GraphAction::MoveTo){edit.a=std::clamp(edit.a,minRatio,maxRatio);return edit;}
 const double from=hz(edit.slot);
 if(from<=0)return edit;
 const auto fits=[&](double target){
  for(std::size_t s=0;s<last.size();++s)if(member(s)){
   const double to=hz(s)*(target/from);const auto note=snapToScale(to,scaleMask);
   const double f=s==edit.slot?target:note.value_or(to);
   if(f<*lowest||f>*highest)return false;
  }
  return true;
 };
 const double semitone=std::exp2(edit.a>from?-1/12.:1/12.);
 for(double target=std::clamp(edit.a,from*minRatio,from*maxRatio);semitone<1?target>from:target<from;target*=semitone){
  const double note=snapToScale(target,scaleMask).value_or(target);
  if((semitone<1?note>from:note<from)&&fits(note)){edit.a=note;return edit;}
 }
 edit.a=from;return edit;
}
// Several selected bands move together: the edit of the dragged band is staged for every other member too (frequency ratio, gain
// delta, on the Dynamic page threshold delta). With piano snap each band goes to its own note of the scale. `last` holds the values
// before the edit, `member(slot)` tells the selection.
template<class Member>
inline void stageGroupMove(const GraphEdit& edit,Member&& member,const GraphStaticValues& last,const dsp::BandState& applied,double gainScale,
                           std::uint16_t scaleMask,GraphStaticValues& bands,DynamicHostValues& dynamics){
 using Registry=plugin::ParameterRegistry;
 constexpr auto field=plugin::BandParameter::Frequency;
 constexpr auto fi=std::size_t(field);
 if(edit.slot>=last.size())return;
 const auto from=Registry::fromNormalized(field,last[edit.slot][fi]);
 for(std::size_t t=0;t<last.size();++t){
  if(t==edit.slot||!member(t))continue;
  auto e=edit;e.slot=t;
  if(edit.action==GraphAction::MoveTo){
   const auto old=Registry::fromNormalized(field,last[t][fi]);
   if(!from||!old||*from<=0)continue;
   const double target=*old*(edit.a/ *from);
   const auto note=snapToScale(target,scaleMask);
   e.a=note?*note:target;
  }
  (void)stageGraphEdit(e,bands,dynamics,nullptr,applied[t]?&*applied[t]:nullptr,gainScale);
 }
}
}

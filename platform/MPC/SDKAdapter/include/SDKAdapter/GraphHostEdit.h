#pragma once
#include <SDKAdapter/BandBinding.h>
#include <SDKAdapter/HostBank.h>
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/LiveGraphTouch.h>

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
// A move between equal-valued bands still swaps their identities. Reset of a
// factory-valued band must also retire its id before any queued drag arrives.
inline bool graphIdentityChange(GraphAction action)noexcept{
 return action==GraphAction::Add||action==GraphAction::Reset||action==GraphAction::MoveSlot;
}
// Stage against accepted host values. No engine/host calls: worker commits the
// complete staged transaction before publishing its stable host parameters.
inline std::optional<std::size_t> stageGraphEdit(const GraphEdit& edit,double fs,GraphStaticValues& bands,DynamicHostValues& dynamics,const HostBank* accepted=nullptr,const dsp::BandConfig* applied=nullptr,double gainScale=dsp::eq_parameters::scaleDefault){
 using Field=plugin::BandParameter;
 using Registry=plugin::ParameterRegistry;
 constexpr auto enabled=std::size_t(Field::Enabled);
 if(edit.slot>=bands.size()||!std::isfinite(edit.a)||!std::isfinite(edit.b)||!std::isfinite(fs)||fs<=40)return {};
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
  for(std::size_t i=0;i<f.size();++i){auto n=BandBinding::read(config,plugin::bandFields[i].field,48000);if(!n)return {};f[i]=float(*n);}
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
  auto lo=Registry::fromNormalized(field,0,fs),hi=Registry::fromNormalized(field,1,fs),old=Registry::fromNormalized(field,band[idx],fs);
  if(!lo||!hi||!old)return false;
  auto value=std::clamp(multiply?*old*amount:*old+amount,*lo,*hi);
  auto result=Registry::toNormalized(field,value,fs);if(!result)return false;
  band[idx]=float(*result);return true;
 };
 const auto vertical=[&]{
  if(edit.b==0)return true;
  const auto decoded=applied?std::optional<dsp::BandConfig>{}:BandBinding::edit({},Field::Type,band[std::size_t(Field::Type)],fs);
  if(!applied&&!decoded)return false;
  const auto& config=applied?*applied:*decoded;
  using Type=dsp::FilterType;
  switch(config.type){
   case Type::LowCut:case Type::HighCut:
    // At the cutoff the Q-mode section magnitude is Q. A dB step
    // therefore maps directly to a ratio, using the applied slope.
    return config.cutSlope!=0||config.brickwall||numeric(Field::Q,std::pow(10.,edit.b/20.),true);
   case Type::LowShelf:case Type::HighShelf:
    // The marker is at the shelf midpoint, where the response is half the scaled gain in dB.
    return gainScale==0||numeric(Field::Gain,2.*edit.b*100./gainScale,false);
   case Type::Bell:
    return gainScale==0||numeric(Field::Gain,edit.b*100./gainScale,false);
   case Type::TiltShelf:
    return numeric(Field::Gain,edit.b,false);
   default:return true;
  }
 };
 switch(edit.action){
  case GraphAction::Move:
   if(edit.a<=0||!numeric(Field::Frequency,edit.a,true)||!vertical())return {};
   band[enabled]=1;   // dragging a bypassed band switches it on: its gain and curve are only drawn and heard while it is on
   break;
  case GraphAction::MoveTo:{
   auto lo=Registry::fromNormalized(Field::Frequency,0,fs),hi=Registry::fromNormalized(Field::Frequency,1,fs);
   if(!lo||!hi||edit.a<=0)return {};
   auto f=Registry::toNormalized(Field::Frequency,std::clamp(edit.a,*lo,*hi),fs);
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
   auto lo=Registry::fromNormalized(Field::Frequency,0,fs),hi=Registry::fromNormalized(Field::Frequency,1,fs);
   auto gl=Registry::fromNormalized(Field::Gain,0,fs),gh=Registry::fromNormalized(Field::Gain,1,fs);
   if(!lo||!hi||!gl||!gh)return {};
   auto f=Registry::toNormalized(Field::Frequency,std::clamp(edit.a,*lo,*hi),fs);
   auto g=Registry::toNormalized(Field::Gain,std::clamp(edit.b,*gl,*gh),fs);if(!f||!g)return {};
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
}

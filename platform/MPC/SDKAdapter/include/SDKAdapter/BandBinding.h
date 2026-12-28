#pragma once
#include <ParameterRegistry/ParameterRegistry.h>
#include <ParametricEQ/ParametricEQ.h>
#include <SDKAdapter/SlotDefaults.h>
#include <array>
#include <optional>

namespace synthyboy::mpc {
// Platform-independent preparation bridge. These are internal registry IDs,
// never advertised as MPC/VST host indices. One control-thread producer.
class BandBinding {
 using Registry = plugin::ParameterRegistry;
 using Field = plugin::BandParameter;
 using Config = dsp::BandConfig;
 // Explicit provisional choice order; independent of enum ordinals.
 static constexpr std::array<dsp::FilterType,10> types{
  dsp::FilterType::Bell,dsp::FilterType::LowShelf,dsp::FilterType::HighShelf,
  dsp::FilterType::LowCut,dsp::FilterType::HighCut,dsp::FilterType::Notch,
  dsp::FilterType::BandPass,dsp::FilterType::AllPass,dsp::FilterType::TiltShelf,dsp::FilterType::FlatTilt};
 static constexpr std::array<dsp::Placement,5> placements{
  dsp::Placement::Stereo,dsp::Placement::Left,dsp::Placement::Right,dsp::Placement::Mid,dsp::Placement::Side};
 template<class T,std::size_t N>
 static std::optional<double> normalized(const std::array<T,N>& choices,T value) noexcept {
  for(std::size_t i=0;i<N;++i)if(choices[i]==value)return double(i)/double(N-1);
  return {};
 }
public:
 // Names in the order of `types` and `placements`; the skin generator reads them from here.
 static constexpr std::array<const char*,types.size()> typeNames{
  "Bell","Low Shelf","High Shelf","Low Cut","High Cut","Notch","Band Pass","All Pass","Tilt Shelf","Flat Tilt"};
 static constexpr std::array<const char*,placements.size()> placementNames{"Stereo","Left","Right","Mid","Side"};
 // The choice a host value stands for, as edit() decodes it. Null for the numeric fields.
 static const char* choiceName(Field field,double n) noexcept {
  if(!(n>=0&&n<=1))return nullptr;
  if(field==Field::Enabled)return n>=.5?"On":"Off";
  if(field==Field::Type)return typeNames[std::size_t(std::lround(n*(types.size()-1)))];
  if(field==Field::Placement)return placementNames[std::size_t(std::lround(n*(placements.size()-1)))];
  return nullptr;
 }
 using NormalizedBand=std::array<float,plugin::bandFieldCount>;
 static std::optional<Config> decode(const Config& seed,const NormalizedBand& values) noexcept {
  auto current=seed;
  for(std::size_t i=0;i<values.size();++i){auto next=edit(current,plugin::bandFields[i].field,values[i]);if(!next)return {};current=*next;}
  return current;
 }
 static std::optional<Config> edit(const Config& current,Field field,double n) noexcept {
  if(!std::isfinite(n)||n<0||n>1)return {};
  auto next=current;
  switch(field){
   case Field::Frequency:case Field::Gain:case Field::Q:{
    auto v=Registry::fromNormalized(field,n);if(!v)return {};
    if(field==Field::Frequency)next.frequency=*v;
    else if(field==Field::Gain)next.gain=*v;
    else next.q=*v;
    break;}
   case Field::Enabled:next.enabled=n>=.5;break;
   case Field::Type:next.type=types[static_cast<std::size_t>(std::lround(n*(types.size()-1)))];break;
   case Field::Placement:next.placement=placements[static_cast<std::size_t>(std::lround(n*(placements.size()-1)))];break;
   default:return {};
  }
  return next;
 }
 static std::optional<double> read(const Config& config,Field field) noexcept {
  switch(field){
   case Field::Frequency:return Registry::toNormalized(field,config.frequency);
   case Field::Gain:return Registry::toNormalized(field,config.gain);
   case Field::Q:return Registry::toNormalized(field,config.q);
   case Field::Enabled:return config.enabled?1.:0.;
   case Field::Type:return normalized(types,config.type);
   case Field::Placement:return normalized(placements,config.placement);
   default:return {};
  }
 }
 // Caller owns the control-side configuration, including preset synchronization.
 // Only publish the proposed state when the engine accepts the queued edit.
 template<class Engine>
 static bool enqueue(Engine& engine,std::uint32_t internalId,std::array<std::optional<Config>,dsp::eq_parameters::capacity>& bands,double n) noexcept {
  auto address=Registry::decode(internalId);if(!address)return false;
  auto& current=bands[address->slot];if(!current)return false;
  auto next=edit(*current,address->field,n);
  if(!next||!engine.enqueueBand(address->slot,*next))return false;
  current=*next;return true;
 }
};
}

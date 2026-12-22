#pragma once
#include <ParameterRegistry/SpscQueue.h>
#include <ParametricEQ/ParameterContract.h>
#include <cmath>
#include <array>
#include <string_view>
#include <algorithm>
#include <optional>
namespace synthyboy::plugin {
// Internal IDs only. Never reuse existing numeric fields. Host ABI mapping is separate.
enum class BandParameter : std::uint32_t {
#define BAND_FIELD(name, offset, key, label, qlink) name=offset,
#include <ParameterRegistry/BandFields.def>
#undef BAND_FIELD
};
struct BandFieldDescriptor { BandParameter field; std::string_view key,label; unsigned qlink; };
inline constexpr BandFieldDescriptor bandFields[]={
#define BAND_FIELD(name, offset, key, label, qlink) {BandParameter::name,#key,label,qlink},
#include <ParameterRegistry/BandFields.def>
#undef BAND_FIELD
};
inline constexpr std::size_t bandFieldCount=sizeof(bandFields)/sizeof(bandFields[0]);
inline constexpr bool validBandFields() noexcept {
 for(std::size_t i=0;i<bandFieldCount;++i){
  if(static_cast<std::size_t>(bandFields[i].field)!=i||i>=16||bandFields[i].qlink>16)return false;
  for(std::size_t j=0;j<i;++j)if(bandFields[i].key==bandFields[j].key||(bandFields[i].qlink&&bandFields[i].qlink==bandFields[j].qlink))return false;
 }
 return true;
}
static_assert(validBandFields(),"Invalid band registry order");
struct BandAddress {std::size_t slot;BandParameter field;};
class ParameterRegistry {
 static constexpr std::uint32_t base=0x1000, stride=16;
public:
 static std::optional<std::uint32_t> id(std::size_t slot,BandParameter p) noexcept {
  const auto f=static_cast<std::uint32_t>(p);
  if(slot>=dsp::eq_parameters::capacity||f>=bandFieldCount)return {};
  return base+static_cast<std::uint32_t>(slot)*stride+f;
 }
 static std::optional<BandAddress> decode(std::uint32_t value) noexcept {
  if(value<base)return {};
  const auto off=value-base, slot=off/stride, f=off%stride;
  if(slot>=dsp::eq_parameters::capacity||f>=bandFieldCount)return {};
  return BandAddress{slot,static_cast<BandParameter>(f)};
 }
 // Numeric continuous fields only; enum mappings are deliberately not committed to a host ABI.
 static std::optional<double> fromNormalized(BandParameter p,double n,double fs) noexcept {
  using namespace dsp::eq_parameters;
  if(!std::isfinite(n)||n<0||n>1)return {};
  double lo=0,hi=0;bool log=false;
  switch(p){case BandParameter::Frequency:if(!std::isfinite(fs))return {};lo=frequencyMin;hi=std::min(frequencyMax,fs*.49);log=true;break;
   case BandParameter::Q:lo=qMin;hi=qMax;log=true;break;
   case BandParameter::Gain:lo=gainMin;hi=gainMax;break;default:return {};}
  if(!(hi>lo))return {};
  if(n==0)return lo;
  if(n==1)return hi;
  return std::clamp(log?std::exp(std::log(lo)+n*(std::log(hi)-std::log(lo))):lo+n*(hi-lo),lo,hi);
 }
 static std::optional<double> toNormalized(BandParameter p,double value,double fs) noexcept {
  auto lo=fromNormalized(p,0,fs),hi=fromNormalized(p,1,fs);
  if(!lo||!hi||!std::isfinite(value)||value<*lo||value>*hi)return {};
  if(p==BandParameter::Gain)return (value-*lo)/(*hi-*lo);
  return (std::log(value)-std::log(*lo))/(std::log(*hi)-std::log(*lo));
 }
};
}

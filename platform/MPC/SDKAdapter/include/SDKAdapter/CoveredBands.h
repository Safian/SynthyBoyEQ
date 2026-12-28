#pragma once
// Which bands change almost nothing because a cut of another band has already taken their range away: for a note in the graph.
// Display only: the engine runs every band that is on. The rule is strict, since a wrong note would talk the user out of a band that works:
// - Without the band, every level between 5 Hz and the top changes by less than 0.05 dB, or by less than 1/1000 (-60 dB) of the loudest
//   part of the whole curve.
// - Other bands count at their worst: a dynamic band at the end of its Range that hides less, a band on another channel only where it boosts.
// - A band that is meant to do nothing now (0 dB, All Pass, dynamic, off) gets no note.
// The level is that of the track itself. A minimum-phase band still turns the phase, so the note does not say that it can go without a trace.
#include <DynamicEQ/DynamicEQ.h>
#include <PresetManager/PresetManager.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <optional>
namespace synthyboy::mpc {
class CoveredBands {
public:
 static constexpr std::size_t capacity=dsp::ParametricEQ::capacity;
 using Shapes=std::array<std::optional<dsp::DynamicShape>,capacity>;   // the dynamic bands at the end of their Range
 static constexpr double threshold=1e-3,unheard=.00577;   // 0.05 dB
 // The slot of the cut that covers a band, or -1.
 std::array<int,capacity> by{};
 // respond(plan, hz, z1): the response of one band as the running phase mode aims at it.
 template<class Respond> void find(const plugin::PluginConfig& config,const dsp::ParametricEQ::PreparedBank& plans,const Shapes& shapes,double fs,Respond&& respond) {
  using Type=dsp::FilterType;using P=dsp::Placement;
  by.fill(-1);
  std::array<std::size_t,capacity> on{};std::size_t count=0;bool cut=false;
  for(std::size_t s=0;s<capacity;++s){
   const auto& b=config.bands[s];
   if(!(b&&b->enabled)&&!shapes[s])continue;
   on[count++]=s;cut|=b&&b->enabled&&cuts(b->type);
  }
  const auto& spectral=config.advanced.spectral;
  if(!cut||count<2||(config.advanced.spectralFFT!=0&&!spectral.bypass&&spectral.rangeDb>0))return;   // a stage that raises quiet parts
  const double top=std::min(20000.,fs*.49);
  if(!(top>lowest))return;
  for(std::size_t i=0;i<steps;++i)hz_[i]=lowest*std::pow(top/lowest,double(i)/double(steps-1));
  std::size_t points=steps;
  for(std::size_t k=0;k<count;++k){   // narrow bands have their peak between the steps
   const auto s=on[k];const auto& b=config.bands[s];
   const auto add=[&](double f){if(f>lowest&&f<top)hz_[points++]=f;};
   if(b&&b->enabled)add(b->frequency);
   if(shapes[s])add(config.dynamics[s]->frequency);
  }
  for(std::size_t i=0;i<points;++i){
   const auto z1=std::polar(1.,-2*dsp::pi*hz_[i]/fs);
   for(std::size_t k=0;k<count;++k){
    const auto s=on[k];const auto& b=config.bands[s];
    auto& r=response_[k][i];
    r.set=b&&b->enabled?respond(plans[s],hz_[i],z1):std::complex<double>{1.};
    r.high=r.low=std::abs(r.set);
    if(shapes[s]){const double moved=r.high*std::abs(shapes[s]->response(z1));r.high=std::max(r.high,moved);r.low=std::min(r.low,moved);}
   }
  }
  // Channel of a band, none when its static and its dynamic part are on different ones.
  const auto placement=[&](std::size_t s)->std::optional<P>{
   const auto& b=config.bands[s];
   if(!shapes[s])return b->placement;
   const auto moving=config.dynamics[s]->placement;
   return b&&b->enabled&&b->placement!=moving?std::optional<P>{}:moving;
  };
  bool sides=false,middle=false;
  for(std::size_t k=0;k<count;++k){const auto p=placement(on[k]);sides|=!p||p==P::Left||p==P::Right;middle|=!p||p==P::Mid||p==P::Side;}
  for(std::size_t a=0;a<count;++a){
   const auto slot=on[a];const auto& band=config.bands[slot];
   if(!band||!band->enabled||shapes[slot]||band->type==Type::AllPass)continue;
   // A stereo band is one factor of the whole curve, whatever the order. On one channel its phase counts too, because the channels are
   // added again, and a cut hides it only if no band mixes the channels in between.
   const auto own=band->placement;const bool stereo=own==P::Stereo;
   const auto shares=[&](std::size_t s){const auto p=placement(s);return p==P::Stereo||(p==own&&!(sides&&middle));};
   double worst=0,loudest=0,acts=0,most=-1;std::size_t where=0;
   for(std::size_t i=0;i<points;++i){
    double high=1,low=1;
    for(std::size_t k=0;k<count;++k)if(k!=a){
     const auto& r=response_[k][i];const bool same=shares(on[k]);
     high*=same?r.high:std::max(1.,r.high);low*=same?r.low:std::min(1.,r.low);
    }
    const auto h=response_[a][i].set;const double level=std::abs(h),change=stereo?std::abs(1-level):std::abs(1.-h);
    if(change>unheard)worst=std::max(worst,high*change);
    if(hz_[i]>=20){loudest=std::max(loudest,low*std::min(1.,level));acts=std::max(acts,std::abs(std::log10(std::max(level,1e-15))));}
    if(change>most){most=change;where=i;}
   }
   if(!(worst<=threshold*loudest)||loudest<.01||acts<.05)continue;   // 0.05: the band by itself changes a level by 1 dB or more
   double deepest=.1;
   for(std::size_t k=0;k<count;++k)if(k!=a){
    const auto s=on[k];const auto& b=config.bands[s];
    if(b&&b->enabled&&!shapes[s]&&cuts(b->type)&&shares(s)&&response_[k][where].high<deepest){deepest=response_[k][where].high;by[slot]=int(s);}
   }
  }
 }
private:
 static constexpr double lowest=5;          // below what is heard, but not below what moves a speaker
 static constexpr std::size_t steps=120;    // ten in an octave
 static bool cuts(dsp::FilterType t) noexcept {return t==dsp::FilterType::LowCut||t==dsp::FilterType::HighCut||t==dsp::FilterType::BandPass;}
 struct Point {std::complex<double> set;double high=1,low=1;};
 std::array<double,steps+2*capacity> hz_{};
 std::array<std::array<Point,steps+2*capacity>,capacity> response_{};
};
}

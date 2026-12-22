#pragma once
#include <PresetManager/PresetManager.h>
#include <Interaction/Interaction.h>
#include <SDKAdapter/BandBinding.h>

namespace synthyboy::mpc {
// Control-thread operations over the canonical preset snapshot.
class EQActions {
 using Manager=plugin::PresetManager;
 using Config=plugin::PluginConfig;
 static bool occupied(const Config& s,std::size_t slot) noexcept {
  return slot<s.bands.size()&&s.bands[slot].has_value();
 }
 static bool cut(const Config& s,std::size_t slot) noexcept {
  return occupied(s,slot)&&(s.bands[slot]->type==dsp::FilterType::LowCut||s.bands[slot]->type==dsp::FilterType::HighCut);
 }
 static bool commit(Manager& m,const Config& next,bool stopped) {
  return stopped?m.commit(next):m.commitLive(next);
 }
public:
 enum class CutMode {LegacyQ,Butterworth,Brickwall};
 static std::optional<CutMode> mode(const Manager& m,std::size_t slot) noexcept {
  const auto& s=m.state();if(!cut(s,slot))return {};
  const auto& b=*s.bands[slot];
  return b.brickwall?CutMode::Brickwall:b.cutSlope==0?CutMode::LegacyQ:CutMode::Butterworth;
 }
 static std::optional<double> slope(const Manager& m,std::size_t slot) noexcept {
  const auto& s=m.state();if(!cut(s,slot)||s.bands[slot]->brickwall||s.bands[slot]->cutSlope==0)return {};
  return s.bands[slot]->cutSlope;
 }
 static bool setSlope(Manager& m,std::size_t slot,double value,bool stopped=false) {
  using namespace dsp::cut_parameters;
  auto s=m.state();if(!cut(s,slot)||!std::isfinite(value)||value<minSlope||value>maxSlope)return false;
  if(!dsp::discreteSlope(value)&&(!stopped||!s.advanced.linearPhaseTaps))return false;
  s.bands[slot]->cutSlope=value;s.bands[slot]->brickwall=false;
  return commit(m,s,stopped);
 }
 static bool setMode(Manager& m,std::size_t slot,CutMode mode,bool stopped=false) {
  auto s=m.state();if(!cut(s,slot))return false;
  auto& b=*s.bands[slot];
  switch(mode){
   case CutMode::LegacyQ:b.cutSlope=0;b.brickwall=false;break;
   case CutMode::Butterworth:if(!b.cutSlope)b.cutSlope=dsp::cut_parameters::minSlope;b.brickwall=false;break;
   case CutMode::Brickwall:
    if(!stopped||!s.advanced.linearPhaseTaps||b.placement!=dsp::Placement::Stereo)return false;
    b.brickwall=true;break;
   default:return false;
  }
  return commit(m,s,stopped);
 }
 static bool solo(Manager& m,std::size_t slot,bool enabled) noexcept {
  if(!enabled)return m.clearAudition();
  const auto& s=m.state();return occupied(s,slot)&&s.bands[slot]->enabled&&m.auditionBand(slot);
 }
 static std::optional<std::size_t> add(Manager& m,double fs,dsp::BandConfig band={},bool stopped=false) {
  auto s=m.state();dsp::BandEditor editor(fs);
  if(!editor.replace(s.bands))return {};
  auto slot=editor.add(band);if(!slot||s.dynamics[*slot])return {};
  s.bands=editor.state();return commit(m,s,stopped)?slot:std::nullopt;
 }
 static bool erase(Manager& m,double fs,std::size_t slot,bool stopped=false) {
  auto s=m.state();dsp::BandEditor editor(fs);
  if(!editor.replace(s.bands)||!editor.select(slot)||!editor.eraseSelected())return false;
  s.bands=editor.state();s.dynamics[slot].reset();
  return commit(m,s,stopped);
 }
 static std::optional<std::size_t> duplicate(Manager& m,double fs,std::size_t source,bool stopped=false) {
  auto s=m.state();dsp::BandEditor editor(fs);
  if(!editor.replace(s.bands))return {};
  auto slot=editor.duplicate(source);if(!slot||s.dynamics[*slot])return {};
  s.bands=editor.state();s.dynamics[*slot]=s.dynamics[source];
  return commit(m,s,stopped)?slot:std::nullopt;
 }
 // Numeric entry as one atomic transaction on the canonical snapshot. A dynamic
 // band keeps following its static frequency, as in graph moves.
 static bool enter(Manager& m,double fs,std::size_t slot,dsp::NumericField field,double value,bool stopped=false) {
  auto s=m.state();dsp::BandEditor editor(fs);
  if(!editor.replace(s.bands)||!editor.setValue(slot,field,value))return false;
  s.bands=editor.state();
  if(field==dsp::NumericField::Frequency&&s.dynamics[slot])s.dynamics[slot]->frequency=s.bands[slot]->frequency;
  return commit(m,s,stopped);
 }
 // Text entry on the focused band of the canonical selection.
 static bool enter(Manager& m,double fs,const dsp::BandSelection& selection,dsp::NumericField field,std::string_view text,bool stopped=false) {
  const auto slot=selection.primary();const auto value=dsp::parseNumeric(text,field);
  return slot&&value&&enter(m,fs,*slot,field,*value,stopped);
 }
 static bool split(Manager& m,std::size_t slot,bool midSide) noexcept {
  return m.splitLiveStatic(slot,midSide);
 }
};
}

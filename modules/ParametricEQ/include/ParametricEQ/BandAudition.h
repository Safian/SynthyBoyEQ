#pragma once
#include <ParametricEQ/ParametricEQ.h>

namespace synthyboy::dsp {
// An audition isolates the affected input region rather than boosting the EQ's
// correction. Gain/scale do not affect its level. It is not a persisted band.
struct BandAuditionPlan {BiquadCoefficients coefficients{};Placement placement=Placement::Stereo;};
inline std::optional<BandAuditionPlan> prepareBandAudition(double fs,const BandConfig& b) noexcept {
 ParametricEQ::PreparedBand validated;
 if(!b.enabled||!ParametricEQ::prepareBand(fs,b,validated,eq_parameters::scaleDefault,true))return {};
 std::optional<BiquadCoefficients> c;
 constexpr double butterworthQ=.7071067811865475244;
 switch(b.type){
  case FilterType::Bell:case FilterType::Notch:case FilterType::BandPass:c=bandPass(fs,b.frequency,b.q);break;
  case FilterType::LowShelf:case FilterType::LowCut:c=highCut(fs,b.frequency,butterworthQ);break;
  case FilterType::HighShelf:case FilterType::HighCut:c=lowCut(fs,b.frequency,butterworthQ);break;
  case FilterType::TiltShelf:case FilterType::FlatTilt:case FilterType::AllPass:c=BiquadCoefficients{};break; // full-band selected input, not a narrow isolation
  default:return {};
 }
 if(!c)return {};
 return BandAuditionPlan{*c,b.placement};
}
// Audio owner only. Old and new paths run during the transition; the normal
// processing path is always computed by the caller. No allocation or design.
class BandAudition {
 struct Path {RoutedBiquad filter{};bool enabled=false;};
 Path current_{},old_{};std::size_t remaining_=0,total_=0;
 static void render(Path& p,double preL,double preR,double& l,double& r) noexcept {
  if(p.enabled){l=preL;r=preR;p.filter.processSelected(l,r);}
 }
public:
 bool transitioning()const noexcept{return remaining_!=0;}
 bool active()const noexcept{return current_.enabled;}
 bool apply(const std::optional<BandAuditionPlan>& plan,std::size_t fade) noexcept {
  if(transitioning())return false;
  Path next;
  if(plan){if(!next.filter.configure(plan->coefficients,plan->placement))return false;next.enabled=true;}
  if(!current_.enabled&&!next.enabled)return true;
  old_=current_;current_=next;remaining_=total_=fade;return true;
 }
 void reset()noexcept{*this=BandAudition{};}
 void resetHistory()noexcept{current_.filter.reset();old_={};remaining_=total_=0;}
 void process(double preL,double preR,double& l,double& r)noexcept {
  if(remaining_<=1){remaining_=0;render(current_,preL,preR,l,r);return;}
  double oldL=l,oldR=r;render(old_,preL,preR,oldL,oldR);render(current_,preL,preR,l,r);
  const double mix=static_cast<double>(total_-remaining_+1)/static_cast<double>(total_);
  l=oldL+(l-oldL)*mix;r=oldR+(r-oldR)*mix;--remaining_;
 }
};
}

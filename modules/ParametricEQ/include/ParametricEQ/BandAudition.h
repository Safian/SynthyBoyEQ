#pragma once
#include <ParametricEQ/ParametricEQ.h>

namespace synthyboy::dsp {
// An audition isolates the affected input region rather than boosting the EQ's
// correction. Gain/scale do not affect its level. It is not a persisted band.
struct BandAuditionPlan {
 enum class Shape {Full,Band,Low,High};
 BiquadCoefficients coefficients{};Placement placement=Placement::Stereo;Shape shape=Shape::Full;double frequency=0;
};
inline std::optional<BandAuditionPlan> prepareBandAudition(double fs,const BandConfig& b) noexcept {
 ParametricEQ::PreparedBand validated;
 if(!b.enabled||!ParametricEQ::prepareBand(fs,b,validated,eq_parameters::scaleDefault,true))return {};
 std::optional<BiquadCoefficients> c;
 using Shape=BandAuditionPlan::Shape;Shape shape=Shape::Full;
 constexpr double butterworthQ=.7071067811865475244;
 switch(b.type){
  case FilterType::Bell:case FilterType::Notch:case FilterType::BandPass:c=bandPass(fs,b.frequency,b.q);shape=Shape::Band;break;
  case FilterType::LowShelf:case FilterType::LowCut:c=highCut(fs,b.frequency,butterworthQ);shape=Shape::Low;break;
  case FilterType::HighShelf:case FilterType::HighCut:c=lowCut(fs,b.frequency,butterworthQ);shape=Shape::High;break;
  case FilterType::TiltShelf:case FilterType::FlatTilt:case FilterType::AllPass:c=BiquadCoefficients{};break; // full-band selected input, not a narrow isolation
  default:return {};
 }
 if(!c)return {};
 return BandAuditionPlan{*c,b.placement,shape,b.frequency};
}
// Audio owner only. The normal processing path is always computed by the caller. No allocation or design.
// While the same band is dragged the running filter glides to the new coefficients, as the band itself does. Any other
// change crossfades from the old path to a fresh one, and an unchanged plan leaves the filter alone.
class BandAudition {
 struct Path {RoutedBiquad filter{};BandAuditionPlan plan{};bool enabled=false;};
 Path current_{},old_{};std::size_t remaining_=0,total_=0;bool glide_=false;
 static bool same(const BiquadCoefficients& a,const BiquadCoefficients& b)noexcept{return a.b0==b.b0&&a.b1==b.b1&&a.b2==b.b2&&a.a1==b.a1&&a.a2==b.a2;}
 static void render(Path& p,double preL,double preR,double& l,double& r) noexcept {
  if(p.enabled){l=preL;r=preR;p.filter.processSelected(l,r);}
 }
public:
 bool transitioning()const noexcept{return remaining_!=0;}
 bool active()const noexcept{return current_.enabled;}
 bool apply(const std::optional<BandAuditionPlan>& plan,std::size_t fade) noexcept {
  if(transitioning())return false;
  Path next;
  if(plan){if(!next.filter.configure(plan->coefficients,plan->placement))return false;next.plan=*plan;next.enabled=true;}
  if(!current_.enabled&&!next.enabled)return true;
  const bool sameShape=current_.enabled&&next.enabled&&current_.plan.shape==next.plan.shape&&current_.plan.placement==next.plan.placement;
  if(sameShape&&same(current_.plan.coefficients,next.plan.coefficients)){current_.plan=next.plan;return true;}
  glide_=sameShape&&sharesHistory(current_.plan.frequency,next.plan.frequency);
  if(glide_)next.filter.adoptState(current_.filter);
  old_=current_;current_=next;remaining_=total_=fade;return true;
 }
 void reset()noexcept{*this=BandAudition{};}
 void resetHistory()noexcept{if(glide_&&remaining_)current_.filter.glide(current_.plan.coefficients);current_.filter.reset();old_={};remaining_=total_=0;glide_=false;}
 void process(double preL,double preR,double& l,double& r)noexcept {
  if(remaining_<=1){if(remaining_&&glide_)current_.filter.glide(current_.plan.coefficients);remaining_=0;glide_=false;render(current_,preL,preR,l,r);return;}
  const double mix=fadeShape(static_cast<double>(total_-remaining_+1)/static_cast<double>(total_));
  if(glide_){current_.filter.glide(blend(old_.plan.coefficients,current_.plan.coefficients,mix));--remaining_;render(current_,preL,preR,l,r);return;}
  double oldL=l,oldR=r;render(old_,preL,preR,oldL,oldR);render(current_,preL,preR,l,r);
  l=oldL+(l-oldL)*mix;r=oldR+(r-oldR)*mix;--remaining_;
 }
};
}

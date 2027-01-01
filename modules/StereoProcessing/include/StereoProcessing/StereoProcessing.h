#pragma once
#include <Biquad/Biquad.h>
#include <array>
namespace synthyboy::dsp {
enum class Placement { Stereo,Left,Right,Mid,Side };
struct StereoComponents {double mid,side;};
inline StereoComponents midSide(double l,double r) noexcept {return {l*.5+r*.5,l*.5-r*.5};}
// Mono routes use first channel only; stereo returns both. Detector and correction use identical extraction.
inline void selectComponents(Placement p,double& l,double& r) noexcept {switch(p){case Placement::Stereo:break;case Placement::Left:r=0;break;case Placement::Right:l=r;r=0;break;case Placement::Mid:l=midSide(l,r).mid;r=0;break;case Placement::Side:l=midSide(l,r).side;r=0;break;}}
class RoutedBiquad {
 Biquad l_,r_; Placement p_=Placement::Stereo;
public:
 bool configure(BiquadCoefficients c,Placement p) noexcept {if(!c.valid())return false; if(p!=Placement::Stereo&&p!=Placement::Left&&p!=Placement::Right&&p!=Placement::Mid&&p!=Placement::Side)return false;l_.configure(c);r_.configure(c);p_=p;return true;}
 void reset() noexcept {l_.reset();r_.reset();}
 void glide(const BiquadCoefficients& c) noexcept {l_.glide(c);r_.glide(c);}
 // Meaningful only between filters of the same placement.
 void adoptState(const RoutedBiquad& from) noexcept {l_.adoptState(from.l_);r_.adoptState(from.r_);}
 void process(double& l,double& r) noexcept {
  switch(p_){case Placement::Stereo:l=l_.process(l);r=r_.process(r);break;case Placement::Left:l=l_.process(l);break;case Placement::Right:r=r_.process(r);break;case Placement::Mid:{const auto ms=midSide(l,r);double m=ms.mid,s=ms.side;m=l_.process(m);l=m+s;r=m-s;break;}case Placement::Side:{const auto ms=midSide(l,r);double m=ms.mid,s=ms.side;s=l_.process(s);l=m+s;r=m-s;break;}}
 }
 // A block in place. Mid and Side expect mid in the first and side in the second channel, so that a cascade converts once.
 void process(double* l,double* r,std::size_t n) noexcept {
  switch(p_){case Placement::Stereo:Biquad::processStereo(l_,r_,l,r,n);break;case Placement::Left:case Placement::Mid:l_.process(l,n);break;case Placement::Right:r_.process(r,n);break;case Placement::Side:l_.process(r,n);break;}
 }
 // Direct form states by channel; the first channel is the one a mono placement filters.
 std::array<double,2> state(unsigned channel) const noexcept {return (channel||p_==Placement::Right?r_:l_).state();}
 void resume(unsigned channel,const std::array<double,2>& s) noexcept {if(p_==Placement::Right){if(!channel)r_.resume(s);}else(channel?r_:l_).resume(s);}
 // Filter only the selected component, return its contribution in L/R coordinates (zeros elsewhere).
 void processSelected(double& l,double& r) noexcept {
  const auto original=p_;selectComponents(original,l,r);l=l_.process(l);
  switch(original){case Placement::Stereo:r=r_.process(r);break;case Placement::Left:r=0;break;case Placement::Right:r=l;l=0;break;case Placement::Mid:r=l;break;case Placement::Side:r=-l;break;}
 }
};
}

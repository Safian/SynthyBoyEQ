#pragma once
#include <EQMatch/EQMatch.h>
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace synthyboy::mpc {
// The existing EQMatch fitter runs off audio thread.
class Sketch {
 std::vector<dsp::MatchPoint> points_;
public:
 static constexpr std::size_t maxPoints=128;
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
};
}

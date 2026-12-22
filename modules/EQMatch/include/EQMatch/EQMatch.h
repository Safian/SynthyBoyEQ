#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <BellFilter/BellFilter.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <optional>
#include <limits>
#include <stdexcept>
#include <utility>
#include <cstdint>
namespace synthyboy::dsp {
struct MatchPoint {double frequency,sourceDb,referenceDb;};
struct MatchResult {std::vector<BandConfig> bands;double initialRms=0,finalRms=0;};
// Analysis-thread capture on a fixed ascending frequency grid. Input is coherent amplitude.
class MatchCapture {
 std::vector<double> frequencies_,meanPower_,scratch_;std::size_t frames_=0;
public:
 explicit MatchCapture(std::vector<double> frequencies):frequencies_(std::move(frequencies)),meanPower_(frequencies_.size()),scratch_(frequencies_.size()){
  if(frequencies_.size()<3||frequencies_.size()>512)throw std::invalid_argument("capture grid");
  double prev=0;for(double f:frequencies_){if(!std::isfinite(f)||f<=prev)throw std::invalid_argument("capture grid");prev=f;}
 }
 void reset()noexcept{frames_=0;std::fill(meanPower_.begin(),meanPower_.end(),0.);}
 std::size_t frames()const noexcept{return frames_;}
 bool add(const double* amplitude,std::size_t n)noexcept{
  if(!amplitude||n!=meanPower_.size()||frames_==std::numeric_limits<std::size_t>::max())return false;
  for(std::size_t k=0;k<n;++k)if(!std::isfinite(amplitude[k])||amplitude[k]<0||amplitude[k]>1e15)return false;
  ++frames_;for(std::size_t k=0;k<n;++k){const double p=amplitude[k]*amplitude[k];meanPower_[k]+=(p-meanPower_[k])/static_cast<double>(frames_);}return true;
 }
 // Uniform coherent-amplitude FFT grid; DC and Nyquist included.
 bool addSpectrum(const double* amplitude,std::size_t bins,double fs) noexcept {
  if(!amplitude||bins<2||!std::isfinite(fs)||fs<=0||frequencies_.back()>fs*.5)return false;
  for(std::size_t k=0;k<bins;++k)if(!std::isfinite(amplitude[k])||amplitude[k]<0||amplitude[k]>1e15)return false;
  for(std::size_t k=0;k<frequencies_.size();++k){const double index=std::min(static_cast<double>(bins-1),frequencies_[k]/(fs*.5)*static_cast<double>(bins-1));const auto low=static_cast<std::size_t>(index);const auto high=std::min(low+1,bins-1);const double mix=index-low;const double a=amplitude[low],b=amplitude[high];scratch_[k]=std::sqrt((1-mix)*a*a+mix*b*b);}
  return add(scratch_.data(),scratch_.size());
 }
 std::optional<std::vector<MatchPoint>> compare(const MatchCapture& reference,double radiusOctaves=0)const{
  if(!frames_||!reference.frames_||frequencies_!=reference.frequencies_||!std::isfinite(radiusOctaves)||radiusOctaves<0)return {};
  std::vector<MatchPoint> points;points.reserve(frequencies_.size());
  for(std::size_t k=0;k<frequencies_.size();++k){double a=0,b=0;std::size_t count=0;
   for(std::size_t j=0;j<frequencies_.size();++j)if(std::abs(std::log2(frequencies_[j])-std::log2(frequencies_[k]))<=radiusOctaves){a+=10*std::log10(std::max(meanPower_[j],1e-30));b+=10*std::log10(std::max(reference.meanPower_[j],1e-30));++count;}
   points.push_back({frequencies_[k],a/count,b/count});
  }return points;
 }
};
enum class CaptureRole {Source,Reference};
// Analysis/control-thread session. A capture is bound to the selected worker by its caller.
// A new start clears only that role. Non-increasing timestamps are rejected.
class MatchCaptureSession {
 MatchCapture source_,reference_;double fs_;std::optional<CaptureRole> active_;std::optional<std::uint64_t> lastEnd_;
 MatchCapture& capture(CaptureRole role) noexcept{return role==CaptureRole::Source?source_:reference_;}
public:
 MatchCaptureSession(const std::vector<double>& frequencies,double fs):source_(frequencies),reference_(frequencies),fs_(fs){if(!std::isfinite(fs)||fs<=0||frequencies.back()>fs*.5)throw std::invalid_argument("capture sample rate");}
 double sampleRate()const noexcept{return fs_;}
 bool active()const noexcept{return active_.has_value();}
 bool start(CaptureRole role)noexcept{if(active_||(role!=CaptureRole::Source&&role!=CaptureRole::Reference))return false;capture(role).reset();active_=role;lastEnd_.reset();return true;}
 bool addFrame(std::uint64_t end,const double* amplitude,std::size_t bins)noexcept{if(!active_||(lastEnd_&&end<=*lastEnd_))return false;if(!capture(*active_).addSpectrum(amplitude,bins,fs_))return false;lastEnd_=end;return true;}
 bool stop()noexcept{if(!active_)return false;const bool complete=capture(*active_).frames()!=0;active_.reset();return complete;}
 std::optional<std::vector<MatchPoint>> compare(double radiusOctaves=0)const{if(active_)return {};return source_.compare(reference_,radiusOctaves);}
};
// Offline/control-thread fitting only. Cancellation discards the entire proposal.
// Poll before each candidate, so at most one grid scan separates checks.
template<class StopRequested>
std::optional<MatchResult> matchEQ(double fs,const std::vector<MatchPoint>& points,
                                  std::size_t maxBands,double amount,StopRequested stopRequested){
 using namespace eq_parameters;
 const auto n=points.size();
 if(!std::isfinite(fs)||fs<=20||n<3||n>512||maxBands>capacity||
    !std::isfinite(amount)||amount<0||amount>1||stopRequested())return {};
 std::vector<double> residual(n);
 std::vector<std::size_t> order(n);
 double previous=0,energy=0;
 for(std::size_t i=0;i<n;++i){
  const auto& p=points[i];
  if(!validFrequency(fs,p.frequency)||p.frequency<frequencyMin||p.frequency>frequencyMax||
     p.frequency<=previous||!std::isfinite(p.sourceDb)||!std::isfinite(p.referenceDb)||
     std::abs(p.sourceDb)>300||std::abs(p.referenceDb)>300)return {};
  previous=p.frequency;
  order[i]=i;
  residual[i]=(p.referenceDb-p.sourceDb)*amount;
  energy+=residual[i]*residual[i];
 }
 MatchResult result;
 result.initialRms=std::sqrt(energy/n);
 result.bands.reserve(maxBands);
 std::vector<double> trial(n),bestResidual(n),saved(n);
 constexpr double tolerance=1e-10;
 const auto responseDb=[&](const ParametricEQ::PreparedBand& band,std::size_t k){
  return 20*std::log10(std::max(std::abs(ParametricEQ::preparedResponse(band,points[k].frequency)),1e-15));
 };
 // Evaluate the largest residuals first. Squared error is nonnegative, so a
 // candidate cannot win once its partial cost exceeds the best complete cost.
 const auto consider=[&](BandConfig candidate,double& best,BandConfig& chosen){
  candidate.gain=std::clamp(candidate.gain,gainMin,gainMax);
  ParametricEQ::PreparedBand plan;
  if(!ParametricEQ::prepareBand(fs,candidate,plan))return;
  double cost=0;
  for(auto k:order){
   trial[k]=residual[k]-responseDb(plan,k);
   cost+=trial[k]*trial[k];
   if(!(cost<best-tolerance))return;
  }
  best=cost;chosen=candidate;bestResidual.swap(trial);
 };
 for(std::size_t b=0;b<maxBands&&energy>tolerance;++b){
  std::sort(order.begin(),order.end(),[&](auto a,auto b){return std::abs(residual[a])>std::abs(residual[b]);});
  double best=energy;
  BandConfig chosen;
  for(auto i:order){
   if(best<=tolerance)break;
   BandConfig band;
   band.frequency=points[i].frequency;
   const double gain=std::clamp(residual[i],gainMin,gainMax);
   if(std::abs(gain)<1e-8)continue;
   for(double q:{.5,1.,2.,4.,8.}){
    band.q=q;
    for(double scale:{.5,1.,1.5}){
     if(stopRequested())return {};
     band.gain=gain*scale;
     consider(band,best,chosen);
    }
   }
   // The shelf response at its transition frequency is half its gain in dB.
   band.q=std::sqrt(.5);
   band.gain=2*gain;
   for(auto type:{FilterType::LowShelf,FilterType::HighShelf}){
    if(stopRequested())return {};
    band.type=type;
    consider(band,best,chosen);
   }
  }
  if(best>=energy)break;
  result.bands.push_back(chosen);
  residual.swap(bestResidual);
  energy=best;
 }
 // Bounded coordinate descent: adjust each gain against all other bands.
 // Evaluate the true prepared response, including interactions in the residual.
 for(double step:{1.,.5,.25,.125,.0625}){
  if(energy<=tolerance)break;
  for(auto& band:result.bands){
   if(stopRequested())return {};
   ParametricEQ::PreparedBand old;
   if(!ParametricEQ::prepareBand(fs,band,old))return {};
   saved=residual;
   for(std::size_t k=0;k<n;++k)residual[k]+=responseDb(old,k);
   double best=energy;
   auto chosen=band;
   for(double delta:{-step,step}){
    if(stopRequested())return {};
    auto candidate=band;candidate.gain+=delta;
    consider(candidate,best,chosen);
   }
   if(best<energy){band=chosen;energy=best;residual.swap(bestResidual);}
   else residual.swap(saved);
  }
 }
 if(stopRequested())return {};
 result.finalRms=std::sqrt(energy/n);
 return result;
}
inline std::optional<MatchResult> matchEQ(double fs,const std::vector<MatchPoint>& points,std::size_t maxBands,double amount=1){
 return matchEQ(fs,points,maxBands,amount,[]{return false;});
}
}

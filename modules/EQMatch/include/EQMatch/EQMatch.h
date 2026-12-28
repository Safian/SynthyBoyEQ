#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <BellFilter/BellFilter.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <optional>
#include <array>
#include <limits>
#include <stdexcept>
#include <utility>
#include <cstdint>
namespace synthyboy::dsp {
struct MatchPoint {double frequency,sourceDb,referenceDb;};
struct MatchResult {std::vector<BandConfig> bands;double initialRms=0,finalRms=0;};
// Analysis-thread capture on a fixed ascending frequency grid. Input is coherent amplitude.
// Every frame carries its mean square (1 = 0 dBFS). Frames under -70 dBFS, or more than 20 dB below the mean of the frames above
// that, do not count. The sums are kept per 1 dB of frame level, so the gate is the same for any order and length of a capture.
class MatchCapture {
public:
 static constexpr double absoluteGateDb=-70,relativeGateDb=-20;
private:
 static constexpr std::size_t levels=90;   // 1 dB steps from the absolute gate to +20 dBFS
 std::vector<double> frequencies_,power_,scratch_;
 std::array<std::size_t,levels> count_{};std::array<double,levels> energy_{};
 // Calls use(level) for every level that passes the gate and returns their frame count.
 template<class Use> std::size_t gated(Use use)const noexcept{
  double sum=0;std::size_t n=0;
  for(std::size_t i=0;i<levels;++i){sum+=energy_[i];n+=count_[i];}
  if(!n)return 0;
  const double threshold=sum/static_cast<double>(n)*std::pow(10.,relativeGateDb/10);
  std::size_t accepted=0;
  for(std::size_t i=0;i<levels;++i)if(count_[i]&&energy_[i]/static_cast<double>(count_[i])>=threshold){use(i);accepted+=count_[i];}
  return accepted;
 }
 std::vector<double> meanPower()const{
  std::vector<double> mean(frequencies_.size(),0.);
  const auto n=gated([&](std::size_t level){for(std::size_t k=0;k<mean.size();++k)mean[k]+=power_[level*mean.size()+k];});
  if(n)for(auto& p:mean)p/=static_cast<double>(n);
  return mean;
 }
 // Mean power per bin over the band of each grid point (edges half way to the neighbours on the log axis). A band narrower
 // than a bin reads the two bins around the point.
 template<class PowerAt> bool addBands(PowerAt powerAt,std::size_t bins,double fs,double meanSquare)noexcept{
  const double nyquist=fs*.5,df=nyquist/static_cast<double>(bins-1);
  const auto n=frequencies_.size();
  for(std::size_t k=0;k<n;++k){
   const double f=frequencies_[k];
   const double below=std::sqrt(f/(k?frequencies_[k-1]:f*f/frequencies_[1])),above=std::sqrt((k+1<n?frequencies_[k+1]:f*f/frequencies_[n-2])/f);
   const double low=f/below,high=std::min(nyquist,f*above);
   double value=0;
   if(high-low<df){
    const double index=std::min(static_cast<double>(bins-1),f/df);const auto i=static_cast<std::size_t>(index);const double mix=index-static_cast<double>(i);
    value=(1-mix)*powerAt(i)+mix*powerAt(std::min(i+1,bins-1));
   }else{
    double width=0;
    const auto last=std::min(bins-1,static_cast<std::size_t>(high/df+.5));
    for(auto i=static_cast<std::size_t>(std::max(0.,low/df-.5));i<=last;++i){
     const double overlap=std::min(high,(static_cast<double>(i)+.5)*df)-std::max(low,(static_cast<double>(i)-.5)*df);
     if(overlap>0){value+=powerAt(i)*overlap;width+=overlap;}
    }
    value/=width;
   }
   scratch_[k]=std::sqrt(value);
  }
  return add(scratch_.data(),n,meanSquare);
 }
 bool usable(const double* amplitude,std::size_t bins,double fs)const noexcept{
  if(!amplitude||bins<2||!std::isfinite(fs)||fs<=0||frequencies_.back()>fs*.5)return false;
  for(std::size_t k=0;k<bins;++k)if(!std::isfinite(amplitude[k])||amplitude[k]<0||amplitude[k]>1e15)return false;
  return true;
 }
public:
 explicit MatchCapture(std::vector<double> frequencies):frequencies_(std::move(frequencies)){
  if(frequencies_.size()<3||frequencies_.size()>512)throw std::invalid_argument("capture grid");
  double prev=0;for(double f:frequencies_){if(!std::isfinite(f)||f<=prev)throw std::invalid_argument("capture grid");prev=f;}
  power_.resize(levels*frequencies_.size());scratch_.resize(frequencies_.size());
 }
 void reset()noexcept{count_={};energy_={};std::fill(power_.begin(),power_.end(),0.);}
 // Frames that pass the gate.
 std::size_t frames()const noexcept{return gated([](std::size_t){});}
 // Amplitudes on the capture grid. A frame below the absolute gate is valid and does not count.
 bool add(const double* amplitude,std::size_t n,double meanSquare=1)noexcept{
  if(!amplitude||n!=frequencies_.size()||!std::isfinite(meanSquare)||meanSquare<0)return false;
  for(std::size_t k=0;k<n;++k)if(!std::isfinite(amplitude[k])||amplitude[k]<0||amplitude[k]>1e15)return false;
  const double db=10*std::log10(std::max(meanSquare,1e-30));
  if(db<absoluteGateDb)return true;
  const auto level=static_cast<std::size_t>(std::min(db-absoluteGateDb,double(levels-1)));
  ++count_[level];energy_[level]+=meanSquare;
  for(std::size_t k=0;k<n;++k)power_[level*n+k]+=amplitude[k]*amplitude[k];
  return true;
 }
 // Uniform coherent-amplitude FFT grid; DC and Nyquist included.
 bool addSpectrum(const double* amplitude,std::size_t bins,double fs,double meanSquare=1) noexcept {
  if(!usable(amplitude,bins,fs))return false;
  return addBands([&](std::size_t i){return amplitude[i]*amplitude[i];},bins,fs,meanSquare);
 }
 // Both channels of one frame: the mean of their powers.
 bool addSpectrum(const double* left,const double* right,std::size_t bins,double fs,double meanSquare) noexcept {
  if(!usable(left,bins,fs)||!usable(right,bins,fs))return false;
  return addBands([&](std::size_t i){return (left[i]*left[i]+right[i]*right[i])*.5;},bins,fs,meanSquare);
 }
 std::optional<std::vector<MatchPoint>> compare(const MatchCapture& reference,double radiusOctaves=0)const{
  if(!frames()||!reference.frames()||frequencies_!=reference.frequencies_||!std::isfinite(radiusOctaves)||radiusOctaves<0)return {};
  const auto source=meanPower(),target=reference.meanPower();
  std::vector<MatchPoint> points;points.reserve(frequencies_.size());
  for(std::size_t k=0;k<frequencies_.size();++k){double a=0,b=0;std::size_t count=0;
   for(std::size_t j=0;j<frequencies_.size();++j)if(std::abs(std::log2(frequencies_[j])-std::log2(frequencies_[k]))<=radiusOctaves){a+=10*std::log10(std::max(source[j],1e-30));b+=10*std::log10(std::max(target[j],1e-30));++count;}
   points.push_back({frequencies_[k],a/count,b/count});
  }return points;
 }
};
// Level difference (reference minus source) shared by most of the used range: the median, so a boost or cut in part of the spectrum does not shift it.
inline double matchLevelOffset(const std::vector<MatchPoint>& points,double lowHz=0,double highHz=std::numeric_limits<double>::infinity()){
 std::vector<double> d;d.reserve(points.size());for(const auto& p:points)if(p.frequency>=lowHz&&p.frequency<=highHz)d.push_back(p.referenceDb-p.sourceDb);
 if(d.empty())return 0;
 std::sort(d.begin(),d.end());const auto n=d.size();return n%2?d[n/2]:.5*(d[n/2-1]+d[n/2]);
}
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
 // meanSquare is the level of the frame for the capture gate; 1 (0 dBFS) keeps every frame.
 bool addFrame(std::uint64_t end,const double* amplitude,std::size_t bins,double meanSquare=1)noexcept{if(!active_||(lastEnd_&&end<=*lastEnd_))return false;if(!capture(*active_).addSpectrum(amplitude,bins,fs_,meanSquare))return false;lastEnd_=end;return true;}
 bool stop()noexcept{if(!active_)return false;const bool complete=capture(*active_).frames()!=0;active_.reset();return complete;}
 std::optional<std::vector<MatchPoint>> compare(double radiusOctaves=0)const{if(active_)return {};return source_.compare(reference_,radiusOctaves);}
};
// The part of the spectrum a match may change, and by how much.
struct MatchLimits {double lowHz=30,highHz=16000,maxBoostDb=12,maxCutDb=12;};
inline bool validMatchLimits(const MatchLimits& l)noexcept{
 return std::isfinite(l.lowHz)&&std::isfinite(l.highHz)&&l.lowHz>0&&l.highHz>l.lowHz&&
  std::isfinite(l.maxBoostDb)&&l.maxBoostDb>=0&&l.maxBoostDb<=eq_parameters::gainMax&&std::isfinite(l.maxCutDb)&&l.maxCutDb>=0&&l.maxCutDb<=-eq_parameters::gainMin;
}
// Unchanged up to half of the limit, then a tanh knee that approaches the limit.
inline double matchSoftLimit(double db,const MatchLimits& l)noexcept{
 const double limit=db<0?l.maxCutDb:l.maxBoostDb,knee=limit*.5,x=std::abs(db);
 if(x<=knee)return db;
 return limit>0?std::copysign(knee+(limit-knee)*std::tanh((x-knee)/(limit-knee)),db):0.;
}
// 1 inside the range, a raised cosine to 0 over a third of an octave outside it.
inline double matchRangeWeight(double f,const MatchLimits& l)noexcept{
 const double outside=std::max(std::log2(l.lowHz/f),std::log2(f/l.highHz));
 return outside<=0?1.:outside>=1./3?0.:.5+.5*std::cos(pi*outside*3);
}
// Offline/control-thread fitting only. Cancellation discards the entire proposal.
// Poll before each candidate, so at most one grid scan separates checks.
// With limits the target is soft limited and faded to 0 dB outside the range, and bands stay inside both.
template<class StopRequested>
std::optional<MatchResult> matchEQ(double fs,const std::vector<MatchPoint>& points,
                                  std::size_t maxBands,double amount,StopRequested stopRequested,const MatchLimits* limits=nullptr){
 using namespace eq_parameters;
 const auto n=points.size();
 if(!std::isfinite(fs)||fs<=20||n<3||n>512||maxBands>capacity||
    !std::isfinite(amount)||amount<0||amount>1||(limits&&!validMatchLimits(*limits))||stopRequested())return {};
 const double bandMin=limits?std::max(gainMin,-limits->maxCutDb):gainMin,bandMax=limits?std::min(gainMax,limits->maxBoostDb):gainMax;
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
  const double difference=p.referenceDb-p.sourceDb;
  residual[i]=(limits?matchSoftLimit(difference,*limits)*matchRangeWeight(p.frequency,*limits):difference)*amount;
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
  candidate.gain=std::clamp(candidate.gain,bandMin,bandMax);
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
   if(limits&&(band.frequency<limits->lowHz||band.frequency>limits->highHz))continue;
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

#pragma once
#include <EQMatch/EQMatch.h>
#include <SDKAdapter/BandBinding.h>
#include <PresetManager/PresetManager.h>
#include <memory>
namespace synthyboy::mpc {
enum class MatchStatus {Idle,CapturingSource,CapturingReference,SourceReady,ReferenceReady,Ready,Generated,Applied,NoSignal,NoCapacity,Invalid,Conflict};
class MatchWorkflow {
 std::unique_ptr<dsp::MatchCapture> source_,reference_;
 double fs_=0;
 bool sourceActive_=false,referenceActive_=false;
 std::optional<dsp::MatchResult> result_;
 MatchStatus status_=MatchStatus::Idle;
public:
 bool configure(double fs){
  if(!std::isfinite(fs)||fs<=40)return false;
  std::vector<double> grid;
  const auto high=std::min(20000.,fs*.49);
  if(high<=20)return false;
  for(unsigned i=0;i<64;++i)grid.push_back(20*std::pow(high/20,i/63.));
  try{
   auto a=std::make_unique<dsp::MatchCapture>(grid),b=std::make_unique<dsp::MatchCapture>(grid);
   source_=std::move(a);reference_=std::move(b);fs_=fs;clear();return true;
  }catch(...){return false;}
 }
 void clear() noexcept{
  if(source_)source_->reset();if(reference_)reference_->reset();
  sourceActive_=referenceActive_=false;result_.reset();status_=MatchStatus::Idle;
 }
 bool capturing()const noexcept{return sourceActive_||referenceActive_;}
 MatchStatus status()const noexcept{return status_;}
 const std::optional<dsp::MatchResult>& result()const noexcept{return result_;}
 std::size_t sourceFrames()const noexcept{return source_?source_->frames():0;}
 std::size_t referenceFrames()const noexcept{return reference_?reference_->frames():0;}
 void capture(bool source,bool reference)noexcept{
  if(!source_||!reference_)return;
  const bool changed=source!=sourceActive_||reference!=referenceActive_;
  if(!changed)return;
  if(source&&!sourceActive_){source_->reset();result_.reset();}
  if(reference&&!referenceActive_){reference_->reset();result_.reset();}
  sourceActive_=source;referenceActive_=reference;
  status_=source?MatchStatus::CapturingSource:reference?MatchStatus::CapturingReference:
   sourceFrames()&&referenceFrames()?MatchStatus::Ready:sourceFrames()?MatchStatus::SourceReady:referenceFrames()?MatchStatus::ReferenceReady:MatchStatus::NoSignal;
 }
 // Capture from the raw FFT output, not tilted/smoothed/frozen display values.
 void feed(bool reference,const double* amplitude,std::size_t bins)noexcept{
  if(!(reference?referenceActive_:sourceActive_)||!amplitude||bins<2)return;
  double peak=0;for(std::size_t i=0;i<bins;++i){if(!std::isfinite(amplitude[i]))return;peak=std::max(peak,amplitude[i]);}
  if(peak<1e-6)return;
  (reference?reference_:source_)->addSpectrum(amplitude,bins,fs_);
 }
 // Mean levels of both captures on the capture grid (compare overlay); empty until both have frames.
 std::optional<std::vector<dsp::MatchPoint>> points()const{
  if(!source_||!reference_||!source_->frames()||!reference_->frames())return {};
  try{return source_->compare(*reference_,0);}catch(...){return {};}
 }
 bool generate(unsigned count,double smoothing,double amount){
  return generate(count,smoothing,amount,[]{return false;});
 }
 template<class StopRequested> bool generate(unsigned count,double smoothing,double amount,StopRequested stopRequested){
  result_.reset();
  if(capturing()||!sourceFrames()||!referenceFrames()||count<1||count>dsp::eq_parameters::capacity||!std::isfinite(smoothing)||smoothing<0){status_=MatchStatus::Invalid;return false;}
  try{
   auto points=source_->compare(*reference_,smoothing);
   if(points)result_=dsp::matchEQ(fs_,*points,count,amount,stopRequested);
  }catch(...){result_.reset();}
  status_=result_?MatchStatus::Generated:MatchStatus::Invalid;return result_.has_value();
 }
 // Preserve existing enabled and dynamic bands. Never silently replace them.
 bool stage(plugin::PluginConfig& next) noexcept{
  if(!result_||capturing()){status_=MatchStatus::Invalid;return false;}
  auto candidate=next;std::size_t i=0;
  for(std::size_t slot=0;slot<candidate.bands.size()&&i<result_->bands.size();++slot){
   if((candidate.bands[slot]&&candidate.bands[slot]->enabled)||(candidate.dynamics[slot]&&candidate.dynamics[slot]->enabled))continue;
   candidate.bands[slot]=result_->bands[i++];candidate.bands[slot]->enabled=true;
  }
  if(i!=result_->bands.size()){status_=MatchStatus::NoCapacity;return false;}
  next=std::move(candidate);return true;
 }
 void applied(bool ok)noexcept{status_=ok?MatchStatus::Applied:MatchStatus::Conflict;}
};
}

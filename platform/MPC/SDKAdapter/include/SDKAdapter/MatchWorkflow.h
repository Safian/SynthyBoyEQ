#pragma once
#include <EQMatch/EQMatch.h>
#include <SDKAdapter/BandBinding.h>
#include <PresetManager/PresetManager.h>
#include <EQEngine/AnalyzerTap.h>
#include <SpectrumAnalyzer/SpectrumAnalyzer.h>
#include <memory>
namespace synthyboy::mpc {
enum class MatchStatus {Idle,CapturingSource,CapturingReference,SourceReady,ReferenceReady,Ready,Generated,Applied,NoSignal,NoCapacity,Invalid,Conflict};
class MatchWorkflow {
public:
 // Frames of its own, independent of the display FFT settings. A capture needs this much material above the gate.
 static constexpr std::size_t fftSize=2048,hopSamples=1024;
 static constexpr double minimumSeconds=1;
private:
 std::unique_ptr<dsp::MatchCapture> source_,reference_;
 std::unique_ptr<dsp::SpectrumPairStream> sourceStream_,referenceStream_;
 std::vector<double> left_,right_;
 dsp::MatchLimits limits_;
 unsigned input_=0;std::uint64_t epoch_=0;
 double fs_=0;
 bool sourceActive_=false,referenceActive_=false;
 std::optional<dsp::MatchResult> result_;
 MatchStatus status_=MatchStatus::Idle;
 // EQ Match corrects tone. A louder or quieter reference is removed here, otherwise the fit would spend bands on a flat gain.
 std::optional<std::vector<dsp::MatchPoint>> aligned(std::optional<std::vector<dsp::MatchPoint>> points)const{
  if(points){const double offset=dsp::matchLevelOffset(*points,limits_.lowHz,limits_.highHz);for(auto& p:*points)p.referenceDb-=offset;}
  return points;
 }
 bool enough(const dsp::MatchCapture& c)const noexcept{return double(c.frames())*hopSamples>=minimumSeconds*fs_;}
 void analyze(bool reference,dsp::SpectrumPairStream& stream,const float* left,const float* right,std::uint64_t first)noexcept{
  stream.push(left,right,plugin::AnalyzerPacket::frames,first,[&](std::uint64_t,const std::complex<double>* l,const std::complex<double>* r,std::size_t bins){
   const auto& a=stream.analyzer();double meanSquare=0;
   for(std::size_t k=0;k<bins;++k){
    left_[k]=std::abs(l[k])*a.amplitudeScale(k);right_[k]=std::abs(r[k])*a.amplitudeScale(k);
    meanSquare+=(std::norm(l[k])+std::norm(r[k]))*.5*a.powerScale(k);
   }
   feed(reference,left_.data(),right_.data(),bins,meanSquare);
  });
 }
public:
 bool configure(double fs){
  if(!std::isfinite(fs)||fs<=40)return false;
  std::vector<double> grid;
  const auto high=std::min(20000.,fs*.49);
  if(high<=20)return false;
  for(unsigned i=0;i<64;++i)grid.push_back(20*std::pow(high/20,i/63.));
  try{
   auto a=std::make_unique<dsp::MatchCapture>(grid),b=std::make_unique<dsp::MatchCapture>(grid);
   auto c=std::make_unique<dsp::SpectrumPairStream>(fftSize,hopSamples),d=std::make_unique<dsp::SpectrumPairStream>(fftSize,hopSamples);
   left_.resize(fftSize/2+1);right_.resize(fftSize/2+1);
   source_=std::move(a);reference_=std::move(b);sourceStream_=std::move(c);referenceStream_=std::move(d);fs_=fs;clear();return true;
  }catch(...){return false;}
 }
 void clear() noexcept{
  if(source_)source_->reset();if(reference_)reference_->reset();
  if(sourceStream_)sourceStream_->reset();if(referenceStream_)referenceStream_->reset();
  sourceActive_=referenceActive_=false;result_.reset();status_=MatchStatus::Idle;
 }
 const dsp::MatchLimits& limits()const noexcept{return limits_;}
 // A changed range or boost / cut limit discards the generated bands; the captures stay.
 bool limits(const dsp::MatchLimits& l)noexcept{
  if(!dsp::validMatchLimits(l))return false;
  if(l.lowHz==limits_.lowHz&&l.highHz==limits_.highHz&&l.maxBoostDb==limits_.maxBoostDb&&l.maxCutDb==limits_.maxCutDb)return true;
  limits_=l;
  if(result_){result_.reset();if(!capturing())status_=MatchStatus::Ready;}
  return true;
 }
 // Reference input: 0 = before the EQ, 1 = after the EQ (both channels), 2 = right channel before the EQ. The source is always both channels before the EQ.
 void input(unsigned choice)noexcept{
  if(choice>2||choice==input_)return;
  input_=choice;if(referenceStream_)referenceStream_->reset();
 }
 // Every analyzer packet, captured or not.
 void consume(const plugin::AnalyzerPacket& p)noexcept{
  if(!sourceStream_)return;
  if(p.timelineEpoch!=epoch_){epoch_=p.timelineEpoch;sourceStream_->reset();referenceStream_->reset();}
  if(sourceActive_)analyze(false,*sourceStream_,p.preL.data(),p.preR.data(),p.firstSample);else sourceStream_->reset();
  if(referenceActive_)analyze(true,*referenceStream_,input_==1?p.postL.data():input_==2?p.preR.data():p.preL.data(),input_==1?p.postR.data():p.preR.data(),p.firstSample);
  else referenceStream_->reset();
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
  if(source&&!sourceActive_){source_->reset();sourceStream_->reset();result_.reset();}
  if(reference&&!referenceActive_){reference_->reset();referenceStream_->reset();result_.reset();}
  // A finished capture without enough gated material is dropped and reported.
  bool tooShort=false;
  if(sourceActive_&&!source&&!enough(*source_)){source_->reset();tooShort=true;}
  if(referenceActive_&&!reference&&!enough(*reference_)){reference_->reset();tooShort=true;}
  sourceActive_=source;referenceActive_=reference;
  status_=source?MatchStatus::CapturingSource:reference?MatchStatus::CapturingReference:tooShort?MatchStatus::NoSignal:
   sourceFrames()&&referenceFrames()?MatchStatus::Ready:sourceFrames()?MatchStatus::SourceReady:referenceFrames()?MatchStatus::ReferenceReady:MatchStatus::NoSignal;
 }
 // Capture from the raw FFT output, not tilted/smoothed/frozen display values.
 void feed(bool reference,const double* left,const double* right,std::size_t bins,double meanSquare)noexcept{
  if(!(reference?referenceActive_:sourceActive_))return;
  (reference?reference_:source_)->addSpectrum(left,right,bins,fs_,meanSquare);
 }
 // Levels of both captures on the capture grid (compare overlay), the reference aligned to the source; empty until both have frames.
 std::optional<std::vector<dsp::MatchPoint>> points()const{
  if(!source_||!reference_||!source_->frames()||!reference_->frames())return {};
  try{return aligned(source_->compare(*reference_,0));}catch(...){return {};}
 }
 bool generate(unsigned count,double smoothing,double amount){
  return generate(count,smoothing,amount,[]{return false;});
 }
 template<class StopRequested> bool generate(unsigned count,double smoothing,double amount,StopRequested stopRequested){
  result_.reset();
  if(capturing()||!sourceFrames()||!referenceFrames()||count<1||count>dsp::eq_parameters::capacity||!std::isfinite(smoothing)||smoothing<0){status_=MatchStatus::Invalid;return false;}
  try{
   auto points=aligned(source_->compare(*reference_,smoothing));
   if(points)result_=dsp::matchEQ(fs_,*points,count,amount,stopRequested,&limits_);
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
 void noCapacity()noexcept{status_=MatchStatus::NoCapacity;}
};
}

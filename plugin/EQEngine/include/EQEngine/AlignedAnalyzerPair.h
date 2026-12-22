#pragma once
#include <EQEngine/AnalyzerWorker.h>
#include <stdexcept>

namespace synthyboy::plugin {
// One consumer fans out packets to two identical grids. Compare only identical
// exclusive sample-end indices. Pre/external share the input timebase; post
// channels share the output timebase. A cross-timebase comparison requires
// a caller-supplied fixed latency, or an explicit zero-latency guarantee.
class AlignedAnalyzerPair {
 AnalyzerWorker a_,b_;AnalyzerSource first_,second_;
 std::vector<double> frames_;
 std::array<std::uint64_t,AnalyzerPacket::frames> ends_{};
 std::vector<std::uint8_t> flags_;
 std::size_t bins_,count_=0;
 std::vector<float> delay_;std::size_t delayPos_=0;std::uint64_t expected_=0,start_=0,epoch_=0;bool seen_=false,followLatency_=false;
 std::size_t fftSize()const noexcept{return (bins_-1)*2;}
 static bool post(AnalyzerSource s)noexcept{return s==AnalyzerSource::PostLeft||s==AnalyzerSource::PostRight;}
 static bool valid(AnalyzerSource s)noexcept{return s>=AnalyzerSource::PreLeft&&s<=AnalyzerSource::ExternalRight;}
public:
 AlignedAnalyzerPair(std::size_t fft,std::size_t hop,AnalyzerSource first,AnalyzerSource second,bool zeroLatency=false,dsp::WindowFunction w=dsp::WindowFunction::Hann,std::size_t latencySamples=0,bool followReportedLatency=false):a_(fft,hop,first,w),b_(fft,hop,second,w),first_(first),second_(second),frames_(((AnalyzerPacket::frames+hop-1)/hop)*(fft/2+1)),flags_(fft/2+1),bins_(fft/2+1),delay_(latencySamples<=1048576&&post(first)!=post(second)?latencySamples:0),followLatency_(followReportedLatency){
  if(!valid(first)||!valid(second)||(latencySamples>1048576)||(!zeroLatency&&!followReportedLatency&&post(first)!=post(second)&&!latencySamples))throw std::invalid_argument("analyzer timebase");
 }
 void reset()noexcept{a_.reset();b_.reset();count_=0;delayPos_=0;seen_=false;std::fill(delay_.begin(),delay_.end(),0.f);}
 template<class Callback> bool consume(const AnalyzerPacket& p,double floorDb,double maxDifferenceDb,Callback&& cb){
  if(!std::isfinite(floorDb)||!std::isfinite(maxDifferenceDb)||maxDifferenceDb<0)return false;
  const auto* x=analyzerSamples(p,first_);const auto* y=analyzerSamples(p,second_);
  if(!x||!y||p.firstSample>UINT64_MAX-AnalyzerPacket::frames){reset();return false;}
  for(std::size_t i=0;i<AnalyzerPacket::frames;++i)if(!std::isfinite(x[i])||!std::isfinite(y[i])){reset();return false;}
  if(post(first_)!=post(second_)){
   if(followLatency_&&!p.latencyKnown){reset();return false;}
   if(p.latencyKnown&&p.latencySamples!=delay_.size()){
    if(!followLatency_||p.latencySamples>1048576){reset();return false;}
    delay_.assign(p.latencySamples,0.f);reset(); // analysis thread, never audio
   }
  }
  if(seen_&&(p.firstSample!=expected_||p.timelineEpoch!=epoch_))reset();
  if(!seen_){start_=p.firstSample;epoch_=p.timelineEpoch;seen_=true;}
  expected_=p.firstSample+AnalyzerPacket::frames;
  AnalyzerPacket aligned=p;
  if(!delay_.empty()){
   const auto source=post(first_)?second_:first_;float* target=nullptr;
   switch(source){case AnalyzerSource::PreLeft:target=aligned.preL.data();break;case AnalyzerSource::PreRight:target=aligned.preR.data();break;case AnalyzerSource::ExternalLeft:target=aligned.externalL.data();break;case AnalyzerSource::ExternalRight:target=aligned.externalR.data();break;default:break;}
   for(std::size_t i=0;i<AnalyzerPacket::frames;++i){const float next=target[i];target[i]=delay_[delayPos_];delay_[delayPos_]=next;if(++delayPos_==delay_.size())delayPos_=0;}
  }
  count_=0;
  const bool first=a_.consume(aligned,[&](std::uint64_t end,const double* amplitude,const double*,std::size_t n){
   if(count_<frames_.size()/bins_&&n==bins_){ends_[count_]=end;std::copy_n(amplitude,bins_,frames_.data()+count_*bins_);++count_;}
  });
  std::size_t cursor=0;
  const bool second=b_.consume(aligned,[&](std::uint64_t end,const double* amplitude,const double*,std::size_t n){
   while(cursor<count_&&ends_[cursor]<end)++cursor;
   if(end>=start_&&end-start_>=delay_.size()+fftSize()&&cursor<count_&&ends_[cursor]==end&&n==bins_&&dsp::spectrumCollision(frames_.data()+cursor*bins_,amplitude,bins_,floorDb,maxDifferenceDb,flags_.data()))cb(end,flags_.data(),bins_);
  });
  if(!first||!second){reset();return false;}return true;
 }
};
}

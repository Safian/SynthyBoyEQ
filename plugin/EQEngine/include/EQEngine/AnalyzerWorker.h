#pragma once
#include <EQEngine/AnalyzerTap.h>
#include <SpectrumAnalyzer/SpectrumAnalyzer.h>
namespace synthyboy::plugin {
enum class AnalyzerSource {PreLeft,PreRight,PostLeft,PostRight,ExternalLeft,ExternalRight};
// Single source routing contract shared by worker and paired comparisons.
inline const float* analyzerSamples(const AnalyzerPacket& p,AnalyzerSource source) noexcept {
 switch(source){case AnalyzerSource::PreLeft:return p.preL.data();case AnalyzerSource::PreRight:return p.preR.data();case AnalyzerSource::PostLeft:return p.postL.data();case AnalyzerSource::PostRight:return p.postR.data();case AnalyzerSource::ExternalLeft:return p.externalAvailable?p.externalL.data():nullptr;case AnalyzerSource::ExternalRight:return p.externalAvailable?p.externalR.data():nullptr;}
 return nullptr;
}
// Analysis thread only. One selected source per worker; create additional workers for overlays.
class AnalyzerWorker {
 dsp::SpectrumStream stream_;AnalyzerSource source_;
 dsp::SpectrumDisplayState display_;double fs_=0,smoothingMs_=0;std::uint64_t lastFrame_=0,expected_=0,epoch_=0;bool packetSeen_=false;
public:
 AnalyzerWorker(std::size_t fft,std::size_t hop,AnalyzerSource source,dsp::WindowFunction window=dsp::WindowFunction::Hann):stream_(fft,hop,window),source_(source),display_(fft/2+1){}
 void reset() noexcept {stream_.reset();display_.reset();lastFrame_=expected_=0;packetSeen_=false;}
 void select(AnalyzerSource source) noexcept {source_=source;reset();}
 bool configureDisplay(double fs,double smoothingMs)noexcept{if(!std::isfinite(fs)||fs<=0||!std::isfinite(smoothingMs)||smoothingMs<0)return false;fs_=fs;smoothingMs_=smoothingMs;reset();return true;}
 template<class Source,class Callback> std::size_t drain(Source& source,std::size_t budget,Callback&& cb){AnalyzerPacket packet;std::size_t consumed=0;while(consumed<budget&&source.pollAnalyzer(packet)){++consumed;consume(packet,cb);}return consumed;}
 bool setSmoothing(double ms)noexcept{if(!std::isfinite(ms)||ms<0)return false;smoothingMs_=ms;return true;}
 const dsp::SpectrumDisplayState& display()const noexcept{return display_;}
 dsp::SpectrumDisplayState& display()noexcept{return display_;} // consumer thread only
 template<class Callback> bool consume(const AnalyzerPacket& p,Callback&& cb){
  const float* samples=analyzerSamples(p,source_);
  if(!samples){reset();return false;}
  if(packetSeen_&&(p.firstSample!=expected_||p.timelineEpoch!=epoch_))reset();
  const bool ok=stream_.push(samples,AnalyzerPacket::frames,p.firstSample,[&](std::uint64_t end,const double* amplitude,const double* power,std::size_t bins){
   if(fs_>0){const double elapsed=lastFrame_?1000.*(end-lastFrame_)/fs_:0.;display_.update(amplitude,bins,elapsed,smoothingMs_);lastFrame_=end;}
   cb(end,amplitude,power,bins);
  });
  if(!ok){reset();return false;}packetSeen_=true;epoch_=p.timelineEpoch;expected_=p.firstSample+AnalyzerPacket::frames;return true;
 }
};
}

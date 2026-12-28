#pragma once
#include <EQMatch/EQMatch.h>
#include <SpectrumAnalyzer/SpectrumAnalyzer.h>

namespace synthyboy::dsp::offline_capture {
inline constexpr std::size_t maxDecodedSamples=8u*1024u*1024u;
inline constexpr std::uint32_t maxFileBytes=512u*1024u*1024u;
inline bool validRequest(const MatchCaptureSession& session,CaptureRole role,std::size_t fft,std::size_t hop)noexcept {
 return !session.active()&&(role==CaptureRole::Source||role==CaptureRole::Reference)&&fft>=16&&fft<=8192&&!(fft&(fft-1))&&hop&&hop<=fft;
}
 // Finite Hann-windowed sinc, symmetric offline interpolation; cutoff scales down
 // for decimation. Explicit bounded ratio and sample counts, unity DC normalization.
 inline std::optional<std::vector<float>> resample(const std::vector<float>& input,double from,double to){
  constexpr auto limit=maxDecodedSamples;const double ratio=to/from;
  if(!std::isfinite(from)||!std::isfinite(to)||from<=0||to<=0||!std::isfinite(ratio)||ratio<.125||ratio>8||input.empty()||input.size()>limit)return {};
  const double count=std::floor(input.size()*ratio);if(count<1||count>limit)return {};
  std::vector<float> output(static_cast<std::size_t>(count));
  const double cutoff=.94*std::min(1.,ratio);const int radius=static_cast<int>(std::ceil(16/cutoff));
  for(std::size_t i=0;i<output.size();++i){const double position=i/ratio;const auto center=static_cast<std::int64_t>(std::floor(position));double weighted=0,norm=0;
   for(int tap=-radius;tap<=radius;++tap){const auto index=center+tap;if(index<0||index>=static_cast<std::int64_t>(input.size()))continue;const double d=position-index;if(std::abs(d)>=radius)continue;const double arg=pi*cutoff*d;const double w=cutoff*(std::abs(arg)<1e-12?1:std::sin(arg)/arg)*(.5+.5*std::cos(pi*d/radius));weighted+=w*input[static_cast<std::size_t>(index)];norm+=w;}
   if(std::abs(norm)<1e-12)return {};
   output[i]=static_cast<float>(weighted/norm);if(!std::isfinite(output[i]))return {};
  }return output;
 }
// A single transactional ingestion path for decoded PCM from every container.
// Offline/analysis owner only: stream and session allocation happen here.
class CaptureTransaction {
 MatchCaptureSession staged_;SpectrumStream stream_;std::uint64_t position_=0;bool failed_=false;
public:
 CaptureTransaction(const MatchCaptureSession& session,CaptureRole role,std::size_t fft,std::size_t hop,WindowFunction window):staged_(session),stream_(fft,hop,window){if(!validRequest(session,role,fft,hop)||!staged_.start(role))throw std::invalid_argument("capture request");}
 bool push(const float* pcm,std::size_t count){
  if(failed_)return false;
  bool accepted=true;if(!stream_.push(pcm,count,position_,[&](std::uint64_t end,const double* amplitude,const double* power,std::size_t bins){double meanSquare=0;for(std::size_t k=0;k<bins;++k)meanSquare+=power[k];accepted=staged_.addFrame(end,amplitude,bins,meanSquare)&&accepted;})||!accepted){failed_=true;return false;}position_+=count;return true;
 }
 bool finish(MatchCaptureSession& session){if(failed_||!staged_.stop())return false;session=std::move(staged_);return true;}
};
inline bool captureMono(MatchCaptureSession& session,CaptureRole role,const std::vector<float>& pcm,double sourceRate,std::size_t fft,std::size_t hop,WindowFunction window,bool allowResampling){
 if(!validRequest(session,role,fft,hop)||pcm.empty()||pcm.size()>maxDecodedSamples||!std::isfinite(sourceRate)||sourceRate<8000||sourceRate>768000||(!allowResampling&&sourceRate!=session.sampleRate()))return false;
 try{CaptureTransaction capture(session,role,fft,hop,window);const std::vector<float>* samples=&pcm;std::optional<std::vector<float>> converted;
  if(sourceRate!=session.sampleRate()){converted=resample(pcm,sourceRate,session.sampleRate());if(!converted)return false;samples=&*converted;}
  if(samples->size()<fft)return false;
  return capture.push(samples->data(),samples->size())&&capture.finish(session);
 }catch(const std::exception&){return false;}
}
}

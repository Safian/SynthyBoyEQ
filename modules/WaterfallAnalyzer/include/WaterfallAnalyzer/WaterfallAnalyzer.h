#pragma once
#include <SpectrogramAnalyzer/SpectrogramAnalyzer.h>
namespace synthyboy::dsp {
struct WaterfallSlice {std::uint64_t sampleEnd=0;double ageSeconds=0;};
// Reuses the spectrogram history instead of allocating another history. Decay is a visual attenuation only.
inline bool waterfallSlice(const SpectrogramAnalyzer& history,std::size_t age,std::uint64_t now,double fs,double displayDecayDbPerSecond,float* out,std::size_t count,WaterfallSlice& info) noexcept {
 if(!std::isfinite(fs)||fs<=0||!std::isfinite(displayDecayDbPerSecond)||displayDecayDbPerSecond<0||!out||count<history.bins())return false;
 std::uint64_t stamp=0;if(!history.copyFrame(age,out,count,stamp)||stamp>now)return false;
 const double seconds=static_cast<double>(now-stamp)/fs,attenuation=seconds*displayDecayDbPerSecond;if(!std::isfinite(attenuation))return false;
 for(std::size_t i=0;i<history.bins();++i)out[i]=static_cast<float>(std::max(-300.,static_cast<double>(out[i])-attenuation));
 info={stamp,seconds};return true;
}
}

#pragma once
#include <cmath>
#include <cstddef>
#include <algorithm>
namespace synthyboy::dsp {
struct LevelReading {double peak=0,rms=0;bool clip=false,valid=false;};
inline LevelReading measureLevel(const float* x,std::size_t n) noexcept {LevelReading v;if(!x||!n)return v;double e=0;for(std::size_t i=0;i<n;++i){double a=x[i];if(!std::isfinite(a))return {};v.peak=std::max(v.peak,std::abs(a));e+=a*a;}v.rms=std::sqrt(e/n);v.clip=v.peak>=1;v.valid=true;return v;}
}

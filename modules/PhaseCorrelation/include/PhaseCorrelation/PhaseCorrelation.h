#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
namespace synthyboy::dsp {
inline std::optional<double> phaseCorrelation(const float* l,const float* r,std::size_t n) noexcept {if(!l||!r||!n)return {};double ll=0,rr=0,lr=0;for(std::size_t i=0;i<n;++i){double a=l[i],b=r[i];if(!std::isfinite(a)||!std::isfinite(b))return {};ll+=a*a;rr+=b*b;lr+=a*b;}if(ll==0||rr==0)return {};return std::clamp(lr/(std::sqrt(ll)*std::sqrt(rr)),-1.,1.);}
}

#pragma once
#include <StereoProcessing/StereoProcessing.h>
#include <cstddef>
#include <algorithm>
#include <limits>
namespace synthyboy::dsp {
struct GoniometerPoint {float side,mid;};
// Uniform endpoint-preserving selection, bounded by caller capacity. No scaling/clipping/persistence.
inline std::size_t goniometerPoints(const float* left,const float* right,std::size_t n,GoniometerPoint* out,std::size_t capacity) noexcept {
 if(!left||!right||!out||!n||!capacity)return 0;
 const auto count=std::min(n,capacity);
 for(std::size_t k=0;k<count;++k){const auto i=count==1?n-1:static_cast<std::size_t>(static_cast<long double>(k)*(n-1)/(count-1));if(!std::isfinite(left[i])||!std::isfinite(right[i])){out[k]={0,0};continue;}auto ms=midSide(left[i],right[i]);out[k]={static_cast<float>(ms.side),static_cast<float>(ms.mid)};}
 return count;
}
}

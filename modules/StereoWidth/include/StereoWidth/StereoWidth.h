#pragma once
#include <StereoProcessing/StereoProcessing.h>
#include <StereoWidth/ParameterContract.h>
namespace synthyboy::dsp {
struct StereoSample {double left,right;};
inline StereoSample stereoTransform(double l,double r,double percent,double midGain=1,double sideGain=1) noexcept {auto ms=midSide(l,r);double m=ms.mid*midGain,s=ms.side*(percent*.01)*sideGain;return {m+s,m-s};}
inline StereoSample stereoWidth(double l,double r,double percent) noexcept {return stereoTransform(l,r,percent);}
}

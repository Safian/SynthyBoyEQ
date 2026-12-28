#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
namespace synthyboy::dsp {
class Dither {std::uint64_t state_;int bits_=0;
 double uniform() noexcept {state_^=state_>>12;state_^=state_<<25;state_^=state_>>27;return static_cast<double>((state_*UINT64_C(2685821657736338717))>>11)*0x1.0p-53;}
public:
 explicit Dither(std::uint64_t seed=1) noexcept:state_(seed?seed:1){}
 static bool validBits(int bits)noexcept{return bits==0||bits==16||bits==24;}
 int bits()const noexcept{return bits_;}
 bool configure(int bits) noexcept {if(!validBits(bits))return false;bits_=bits;return true;}
 // TPDF noise and rounding total at most 1.5 LSB inside full scale.
 static constexpr double maximumSampleError()noexcept{return 1.5/(std::uint32_t{1}<<15);}
 double process(double x) noexcept {if(bits_==0)return x;if(!std::isfinite(x))return 0;double scale=static_cast<double>(std::uint32_t(1)<<(bits_-1));x=std::clamp(x,-1.,1.-1./scale);double u1=uniform(),u2=uniform();double noise=u1-u2;return std::clamp(std::round(x*scale+noise),-scale,scale-1)/scale;}
};
}

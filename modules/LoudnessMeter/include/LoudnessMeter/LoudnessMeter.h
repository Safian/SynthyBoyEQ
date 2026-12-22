#pragma once
#include <Biquad/Biquad.h>
#include <array>
#include <vector>
#include <stdexcept>
#include <algorithm>
namespace synthyboy::dsp {
// ITU-R BS.1770-5 Annex 1 Tables 1/2, coefficient ordering b0,b1,b2,a1,a2.
inline constexpr BiquadCoefficients kShelf48{1.53512485958697,-2.69169618940638,1.19839281085285,-1.69065929318241,.73248077421585};
inline constexpr BiquadCoefficients kRlb48{1,-2,1,-1.99004745483398,.99007225036621};
inline std::optional<BiquadCoefficients> retuneKStage(BiquadCoefficients c,double fs,double pivot) noexcept {
 if(!validFrequency(fs,pivot))return {};
 if(fs==48000)return c;
 const double k=std::tan(pi*pivot/48000)/std::tan(pi*pivot/fs);
 auto remap=[k](double b0,double b1,double b2){double a=b0+b1+b2,b=2*(b0-b2)*k,d=(b0-b1+b2)*k*k;return std::array<double,3>{a+b+d,2*(a-d),a-b+d};};
 const auto n=remap(c.b0,c.b1,c.b2),d=remap(1,c.a1,c.a2);return normalize(n[0],n[1],n[2],d[0],d[1],d[2]);
}
inline std::optional<std::array<BiquadCoefficients,2>> kWeighting(double fs) noexcept {auto a=retuneKStage(kShelf48,fs,1681.974450955533),b=retuneKStage(kRlb48,fs,38.13547087602444);if(!a||!b)return {};return std::array<BiquadCoefficients,2>{*a,*b};}
class LoudnessMeter {
 std::array<Biquad,2> l_,r_;std::array<double,4> energy_{};std::vector<double> blocks_;
 std::size_t hop_,samples_=0,subBlocks_=0,next_=0,count_=0;double sum_=0;bool failed_=false,overflow_=false;
 static std::size_t checkedHop(double fs){if(!std::isfinite(fs)||fs<8000||fs>384000||std::fmod(fs,10.)!=0)throw std::invalid_argument("loudness Fs must be integral and divisible by ten");return static_cast<std::size_t>(fs/10);}
 static std::size_t checkedCapacity(std::size_t n){if(!n||n>360000)throw std::invalid_argument("loudness capture capacity");return n;}
 static double db(double power)noexcept{return -.691+10*std::log10(power);}
public:
 explicit LoudnessMeter(double fs,std::size_t maxBlocks=6000):blocks_(checkedCapacity(maxBlocks)),hop_(checkedHop(fs)){
  auto k=kWeighting(fs);if(!k)throw std::invalid_argument("K-weighting");for(std::size_t i=0;i<2;++i){if(!l_[i].configure((*k)[i])||!r_[i].configure((*k)[i]))throw std::invalid_argument("K-weighting stability");}
 }
 void reset()noexcept{for(auto& x:l_)x.reset();for(auto& x:r_)x.reset();energy_={};samples_=subBlocks_=next_=count_=0;sum_=0;failed_=overflow_=false;}
 std::size_t blocks()const noexcept{return count_;}
 bool overflowed()const noexcept{return overflow_;}
 bool validCapture()const noexcept{return !failed_&&!overflow_;}
 // Four 100 ms subblock energies give one 400 ms window, with a new gate every 100 ms.
 bool process(float left,float right)noexcept{
  if(failed_||overflow_)return false;
  if(!std::isfinite(left)||!std::isfinite(right)){failed_=true;return false;}
  double a=left,b=right;for(std::size_t i=0;i<2;++i){a=l_[i].process(a);b=r_[i].process(b);}sum_+=a*a+b*b;
  if(++samples_==hop_){energy_[next_]=sum_/hop_;next_=(next_+1)%energy_.size();sum_=0;samples_=0;if(subBlocks_<4)++subBlocks_;
   if(subBlocks_==4){if(count_==blocks_.size()){overflow_=true;return false;}blocks_[count_++]=(energy_[0]+energy_[1]+energy_[2]+energy_[3])*.25;}}
  return true;
 }
 std::optional<double> momentary()const noexcept{if(!validCapture()||subBlocks_<4)return {};double e=(energy_[0]+energy_[1]+energy_[2]+energy_[3])*.25;if(!(e>0))return {};return db(e);}
 // Two passes over completed capture; control/analysis thread only, not the audio callback.
 std::optional<double> integrated()const noexcept{
  if(!validCapture())return {};
  const double absolute=std::pow(10.,(-70+.691)/10);double sum=0;std::size_t n=0;
  for(std::size_t i=0;i<count_;++i)if(blocks_[i]>absolute){sum+=blocks_[i];++n;}
  if(!n)return {};
  const double threshold=std::max(absolute,sum/n*.1);sum=0;n=0;
  for(std::size_t i=0;i<count_;++i)if(blocks_[i]>threshold){sum+=blocks_[i];++n;}
  if(!n)return {};
  return db(sum/n);
 }
};
}

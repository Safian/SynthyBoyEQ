#pragma once
#include <Biquad/Biquad.h>
#include <array>
#include <cstdint>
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
inline double loudnessDb(double energy)noexcept{return -.691+10*std::log10(energy);}
// Two-stage gate of BS.1770 over a histogram of gate blocks, 0.1 LU wide from -70 to +10 LUFS: fixed size for a capture of any length.
// Every block carries the energy that decides the gate and a second energy measured over the same time.
class GatedBlocks {
public:
 static constexpr double floorLufs=-70,stepLu=.1;
 static constexpr std::size_t bins=800;
 void reset()noexcept{count_={};gate_={};other_={};}
 void add(double gate,double other)noexcept{
  if(!(gate>0))return;
  const double level=loudnessDb(gate);if(!(level>floorLufs))return;
  const auto i=static_cast<std::size_t>(std::min((level-floorLufs)/stepLu,double(bins-1)));
  ++count_[i];gate_[i]+=gate;other_[i]+=other;
 }
 // Mean energies {gate, other} of the blocks within 10 LU of the absolutely gated mean; empty without a block above the absolute gate.
 std::optional<std::array<double,2>> means()const noexcept{
  double sum=0;std::uint64_t n=0;
  for(std::size_t i=0;i<bins;++i){sum+=gate_[i];n+=count_[i];}
  if(!n)return {};
  const double threshold=sum/double(n)*.1;double gate=0,other=0;n=0;
  for(std::size_t i=0;i<bins;++i)if(count_[i]&&gate_[i]/double(count_[i])>threshold){gate+=gate_[i];other+=other_[i];n+=count_[i];}
  if(!n)return {};
  return std::array<double,2>{gate/double(n),other/double(n)};
 }
private:
 std::array<std::uint64_t,bins> count_{};std::array<double,bins> gate_{},other_{};
};
class LoudnessMeter {
 std::array<Biquad,2> l_,r_;std::array<double,4> energy_{};GatedBlocks blocks_;
 std::size_t hop_,samples_=0,subBlocks_=0,next_=0,count_=0;double sum_=0,block_=0;bool failed_=false,fresh_=false;
 static std::size_t checkedHop(double fs){if(!std::isfinite(fs)||fs<8000||fs>384000||std::fmod(fs,10.)!=0)throw std::invalid_argument("loudness Fs must be integral and divisible by ten");return static_cast<std::size_t>(fs/10);}
public:
 explicit LoudnessMeter(double fs):hop_(checkedHop(fs)){
  auto k=kWeighting(fs);if(!k)throw std::invalid_argument("K-weighting");for(std::size_t i=0;i<2;++i){if(!l_[i].configure((*k)[i])||!r_[i].configure((*k)[i]))throw std::invalid_argument("K-weighting stability");}
 }
 void reset()noexcept{for(auto& x:l_)x.reset();for(auto& x:r_)x.reset();blocks_.reset();energy_={};samples_=subBlocks_=next_=count_=0;sum_=block_=0;failed_=fresh_=false;}
 std::size_t blocks()const noexcept{return count_;}
 bool validCapture()const noexcept{return !failed_;}
 // True right after the sample that completed a gate block; blockEnergy() is its weighted mean square.
 bool newBlock()const noexcept{return fresh_;}
 double blockEnergy()const noexcept{return block_;}
 // Four 100 ms subblock energies give one 400 ms window, with a new gate every 100 ms.
 bool process(float left,float right)noexcept{
  fresh_=false;
  if(failed_)return false;
  if(!std::isfinite(left)||!std::isfinite(right)){failed_=true;return false;}
  double a=left,b=right;for(std::size_t i=0;i<2;++i){a=l_[i].process(a);b=r_[i].process(b);}sum_+=a*a+b*b;
  if(++samples_==hop_){energy_[next_]=sum_/hop_;next_=(next_+1)%energy_.size();sum_=0;samples_=0;if(subBlocks_<4)++subBlocks_;
   if(subBlocks_==4){block_=(energy_[0]+energy_[1]+energy_[2]+energy_[3])*.25;blocks_.add(block_,block_);++count_;fresh_=true;}}
  return true;
 }
 std::optional<double> momentary()const noexcept{if(!validCapture()||subBlocks_<4)return {};double e=(energy_[0]+energy_[1]+energy_[2]+energy_[3])*.25;if(!(e>0))return {};return loudnessDb(e);}
 // Scans the histogram; control/analysis thread only, not the audio callback.
 std::optional<double> integrated()const noexcept{
  if(!validCapture())return {};
  const auto m=blocks_.means();if(!m)return {};
  return loudnessDb((*m)[0]);
 }
};
}

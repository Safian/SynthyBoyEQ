#pragma once
#include <SpectrumAnalyzer/SpectrumAnalyzer.h>
#include <vector>
#include <cstdint>
#include <stdexcept>
namespace synthyboy::dsp {
// Single analysis-worker owner; UI consumers need an explicit immutable snapshot/handoff.
class SpectrogramAnalyzer {
 std::size_t bins_,capacity_,write_=0,count_=0;std::vector<float> db_;std::vector<std::uint64_t> timestamps_;bool frozen_=false;
 static std::size_t storageSize(std::size_t bins,std::size_t frames){if(bins<2||bins>32769||!frames||frames>16384||frames>16777216/bins)throw std::invalid_argument("spectrogram size");return bins*frames;}
 std::size_t physical(std::size_t age)const noexcept{return (write_+capacity_-1-age)%capacity_;}
public:
 SpectrogramAnalyzer(std::size_t bins,std::size_t frames):bins_(bins),capacity_(frames),db_(storageSize(bins,frames)),timestamps_(frames){}
 std::size_t bins()const noexcept{return bins_;}
 std::size_t frames()const noexcept{return count_;}
 std::size_t capacity()const noexcept{return capacity_;}
 void clear()noexcept{write_=count_=0;}
 void freeze(bool x)noexcept{frozen_=x;}
 bool push(const double* amplitude,std::size_t count,std::uint64_t sampleEnd) noexcept {
  if(!amplitude||count!=bins_)return false;
  if(count_&&sampleEnd<=timestamps_[physical(0)])return false;
  for(std::size_t i=0;i<bins_;++i)if(!std::isfinite(amplitude[i])||amplitude[i]<0)return false;
  if(frozen_)return true;
  for(std::size_t i=0;i<bins_;++i)db_[write_*bins_+i]=static_cast<float>(amplitudeToDb(amplitude[i]));
  timestamps_[write_]=sampleEnd;write_=(write_+1)%capacity_;count_=std::min(count_+1,capacity_);return true;
 }
 bool copyFrame(std::size_t age,float* out,std::size_t count,std::uint64_t& sampleEnd)const noexcept {
  if(age>=count_||!out||count<bins_)return false;
  const auto i=physical(age);std::copy_n(db_.data()+i*bins_,bins_,out);sampleEnd=timestamps_[i];return true;
 }
};
}

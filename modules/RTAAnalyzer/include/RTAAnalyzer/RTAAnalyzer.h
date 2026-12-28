#pragma once
#include <SpectrumAnalyzer/SpectrumAnalyzer.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <stdexcept>
namespace synthyboy::dsp {
struct RTABand {double centerHz,lowHz,highHz;};
// A band level on the dBFS scale of AES17, where a full-scale sine reads 0 dB although its mean square is one half.
inline double rtaLevelDb(double meanSquare) noexcept {return powerToDb(2*meanSquare);}
class RTAAnalyzer {
 struct Weight {std::size_t bin;double fraction;};
 struct Mapping {RTABand band;std::vector<Weight> weights;};
 std::vector<Mapping> maps_;std::vector<double> values_;std::size_t bins_;bool first_=true;
public:
 RTAAnalyzer(std::size_t fftSize,double fs,unsigned bandsPerOctave,double lowHz,double highHz):bins_(fftSize/2+1){
  if(fftSize<2||fftSize>65536||fftSize%2||!std::isfinite(fs)||fs<=0||!bandsPerOctave||bandsPerOctave>24||!std::isfinite(lowHz)||!std::isfinite(highHz)||lowHz<=0||highHz<=lowHz||highHz>fs*.5||std::log2(highHz)-std::log2(lowHz)>32)throw std::invalid_argument("RTA config");
  const double df=fs/fftSize,root=std::exp2(.5/bandsPerOctave);
  const double start=std::ceil(bandsPerOctave*(std::log2(lowHz)-std::log2(1000.))-.5),end=std::floor(bandsPerOctave*(std::log2(highHz)-std::log2(1000.))+.5);
  if(start< -30000||end>30000)throw std::invalid_argument("RTA band index");
  for(int k=static_cast<int>(start);k<=static_cast<int>(end);++k){double center=1000*std::exp2(static_cast<double>(k)/bandsPerOctave);double lo=std::max(lowHz,center/root),hi=std::min(highHz,center*root);if(!(hi>lo))continue;
   Mapping m{{center,lo,hi},{}};
   const std::size_t first=static_cast<std::size_t>(std::max(0.,std::floor(lo/df-.5))),last=std::min(bins_-1,static_cast<std::size_t>(std::ceil(hi/df+.5)));
   for(std::size_t i=first;i<=last;++i){double a=std::max(0.,(static_cast<double>(i)-.5)*df),b=std::min(fs*.5,(static_cast<double>(i)+.5)*df);double overlap=std::min(b,hi)-std::max(a,lo);if(overlap>0&&b>a)m.weights.push_back({i,overlap/(b-a)});}
   maps_.push_back(std::move(m));
  }values_.resize(maps_.size());
 }
 std::size_t bands()const noexcept{return maps_.size();}
 const RTABand& band(std::size_t i)const{return maps_.at(i).band;}
 const double* meanSquare()const noexcept{return values_.data();}
 void reset()noexcept{std::fill(values_.begin(),values_.end(),0.);first_=true;}
 bool update(const double* power,std::size_t count,double elapsedMs=0,double averagingMs=0) noexcept {
  if(!power||count!=bins_||!std::isfinite(elapsedMs)||elapsedMs<0||!std::isfinite(averagingMs)||averagingMs<0)return false;
  for(std::size_t k=0;k<count;++k)if(!std::isfinite(power[k])||power[k]<0||power[k]>1e300)return false;
  const double alpha=(first_||averagingMs==0)?0:std::exp(-elapsedMs/averagingMs);
  for(std::size_t i=0;i<maps_.size();++i){double sum=0;for(auto w:maps_[i].weights)sum+=power[w.bin]*w.fraction;values_[i]=alpha*values_[i]+(1-alpha)*sum;}first_=false;return true;
 }
};
}

#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
namespace synthyboy::dsp {
// Points evenly spaced in log frequency over the bins of one FFT. A point owns every bin from half way to its lower
// neighbour up to half way to its upper one, so that no bin between two points is lost. Where the bins are wider than
// the points there is nothing to collect, and the point interpolates. See docs/mathematics.md.
class LogPoints {
 double low_,high_,step_,binsPerHz_;std::size_t bins_,points_;
 std::size_t binAbove(double hz)const noexcept{return std::min(bins_,static_cast<std::size_t>(std::ceil(hz*binsPerHz_)));}
public:
 static bool valid(std::size_t bins,double fs,double lowHz,double highHz,std::size_t points)noexcept{
  return bins>=2&&points>=2&&std::isfinite(fs)&&fs>0&&std::isfinite(lowHz)&&std::isfinite(highHz)&&lowHz>0&&highHz>lowHz&&highHz<=fs*.5;
 }
 LogPoints(std::size_t bins,double fs,double lowHz,double highHz,std::size_t points):low_(lowHz),high_(highHz),step_(0),binsPerHz_(0),bins_(bins),points_(points){
  if(!valid(bins,fs,lowHz,highHz,points))throw std::invalid_argument("log points");
  step_=std::log(highHz/lowHz)/static_cast<double>(points-1);binsPerHz_=static_cast<double>(bins-1)/(fs*.5);
 }
 std::size_t size()const noexcept{return points_;}
 double frequency(double i)const noexcept{return i<=0?low_:i>=static_cast<double>(points_-1)?high_:low_*std::exp(step_*i);}
 // Owned bins: [first,end). Empty where the bins are wider than the points.
 std::size_t first(std::size_t i)const noexcept{return binAbove(frequency(static_cast<double>(i)-.5));}
 std::size_t end(std::size_t i)const noexcept{return i+1>=points_?std::min(bins_,static_cast<std::size_t>(high_*binsPerHz_)+1):binAbove(frequency(static_cast<double>(i)+.5));}
 template<class At> double interpolate(std::size_t i,At at)const{
  const double position=std::clamp(frequency(static_cast<double>(i))*binsPerHz_,0.,static_cast<double>(bins_-1));
  const auto a=static_cast<std::size_t>(position),b=std::min(a+1,bins_-1);const double x=at(a);
  return x+(at(b)-x)*(position-static_cast<double>(a));
 }
 // Largest value of the owned bins: levels, in dB or as power.
 template<class At> double peak(std::size_t i,At at)const{
  double value=interpolate(i,at);
  for(std::size_t k=first(i),last=end(i);k<last;++k)value=std::max(value,static_cast<double>(at(k)));
  return value;
 }
 // Sum of the owned bins: energy of the band. `at` returns power.
 template<class At> double sum(std::size_t i,At at)const{
  const auto from=first(i),last=end(i);if(from>=last)return interpolate(i,at);
  double value=0;for(std::size_t k=from;k<last;++k)value+=at(k);
  return value;
 }
};
}

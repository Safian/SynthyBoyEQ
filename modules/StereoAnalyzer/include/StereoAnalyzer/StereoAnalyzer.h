#pragma once
#include <SpectrumAnalyzer/SpectrumAnalyzer.h>
#include <PhaseCorrelation/PhaseCorrelation.h>
#include <StereoProcessing/StereoProcessing.h>
namespace synthyboy::dsp {
struct StereoBin {double midPower=0,sidePower=0,sideFraction=0,correlation=0;bool energyValid=false,correlationValid=false;};
struct StereoFrame {double midRms=0,sideRms=0;std::optional<double> correlation,sideFraction;};
class StereoAnalyzer {
 struct CrossPower {double l=0,r=0,cross=0;};
 SpectrumAnalyzer analyzer_;std::vector<std::complex<double>> left_,right_;std::vector<CrossPower> averages_;bool first_=true;StereoFrame frame_{};
public:
 StereoAnalyzer(std::size_t n,WindowFunction w=WindowFunction::Hann):analyzer_(n,w),left_(analyzer_.bins()),right_(analyzer_.bins()),averages_(analyzer_.bins()){}
 std::size_t bins()const noexcept{return averages_.size();}
 void reset()noexcept{std::fill(averages_.begin(),averages_.end(),CrossPower{});first_=true;frame_={};}
 const StereoFrame& frame()const noexcept{return frame_;}
 bool analyze(const float* left,const float* right,std::size_t n,StereoBin* out,std::size_t count,double elapsedMs=0,double averagingMs=0) noexcept {
  if(!analyzer_.analyzePair(left,right,n,left_.data(),right_.data(),bins())||!analyzeSpectra(left_.data(),right_.data(),out,count,elapsedMs,averagingMs))return false;
  double m=0,s=0;for(std::size_t i=0;i<n;++i){auto x=midSide(left[i],right[i]);m+=x.mid*x.mid;s+=x.side*x.side;}
  frame_={std::sqrt(m/n),std::sqrt(s/n),phaseCorrelation(left,right,n),(m+s)>0?std::optional<double>{s/(m+s)}:std::nullopt};return true;
 }
 // For a caller that already has both spectra of this size and window (SpectrumPairStream). frame() is not updated.
 bool analyzeSpectra(const std::complex<double>* L,const std::complex<double>* R,StereoBin* out,std::size_t count,double elapsedMs=0,double averagingMs=0) noexcept {
  if(!L||!R||!out||count<bins()||!std::isfinite(elapsedMs)||elapsedMs<0||!std::isfinite(averagingMs)||averagingMs<0)return false;
  const double alpha=(first_||averagingMs==0)?0:std::exp(-elapsedMs/averagingMs);
  for(std::size_t i=0;i<bins();++i){auto& a=averages_[i];const double scale=analyzer_.powerScale(i);a.l=alpha*a.l+(1-alpha)*std::norm(L[i])*scale;a.r=alpha*a.r+(1-alpha)*std::norm(R[i])*scale;a.cross=alpha*a.cross+(1-alpha)*(L[i]*std::conj(R[i])).real()*scale;
   StereoBin z;z.midPower=std::max(0.,(a.l+a.r+2*a.cross)*.25);z.sidePower=std::max(0.,(a.l+a.r-2*a.cross)*.25);const double sum=z.midPower+z.sidePower;
   if(sum>1e-30){z.energyValid=true;z.sideFraction=std::clamp(z.sidePower/sum,0.,1.);}if(a.l>1e-30&&a.r>1e-30){z.correlationValid=true;z.correlation=std::clamp(a.cross/(std::sqrt(a.l)*std::sqrt(a.r)),-1.,1.);}out[i]=z;
  }
  first_=false;return true;
 }
};
}

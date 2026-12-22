#pragma once
#include <SDKAdapter/AnalyzerScene.h>
#include <limits>
namespace synthyboy::mpc {
// Compare overlay of the Spectrum view (analyzer_compare): the EQ Match captures. Reference = the captured reference levels, aligned to the live spectrum by their mean
// difference (the captures are a mean amplitude on a 64-point grid, the live display has its own scale); Difference = reference minus source on a +-24 dB scale around the middle.
template<class Scene> bool emitCompare(Scene& s,const AnalyzerFrame& f,mpcui::PlotRect r,std::size_t limit){
 const unsigned n=f.cmpCount;
 if(f.settings.compare==0||n<2||f.fs<=0||f.bins<2)return true;
 const double high=std::min(20000.,f.fs*.5);
 std::array<float,64> rows{};
 if(f.settings.compare==1){
  double offset=0;
  for(unsigned i=0;i<n;++i){const double idx=std::clamp(double(f.cmpFreq[i])/(f.fs*.5)*double(f.bins-1),0.,double(f.bins-1));offset+=f.post[std::size_t(idx)]-f.cmpReference[i];}
  offset/=n;
  const mpcui::PlotRange range{6-f.settings.range,6};
  if(!mpcui::emitCurve(s,r,range,{studio::amber,0,1.6f,false,0},n,rows.data(),rows.size(),limit,[&](std::size_t i){return double(f.cmpReference[i])+offset;}))return false;
  s.text(r.x+10,r.y+34,13,"REFERENCE (level aligned)",studio::amber);
 }else{
  const mpcui::PlotRange range{-24,24};
  s.line(r.x,mpcui::dbToPlotRow(0,r,range),r.x+r.width-1,mpcui::dbToPlotRow(0,r,range),.8f,studio::axis);
  if(!mpcui::emitCurve(s,r,range,{studio::pink,0,1.6f,false,0},n,rows.data(),rows.size(),limit,[&](std::size_t i){return double(f.cmpReference[i])-double(f.cmpSource[i]);}))return false;
  s.text(r.x+10,r.y+34,13,"REFERENCE - SOURCE (+-24 dB, centre = 0)",studio::pink);
 }
 (void)high;
 return !s.overflow;
}
template<class Scene> bool emitAnalyzerMode(Scene& s,const AnalyzerFrame& f,mpcui::PlotRect r,std::size_t limit){
 if(!f.valid||!mpcui::validPlot(r,{6-f.settings.range,6}))return false;
 const auto x=[&](double v){return float(r.x+v*(r.width-1));};
 const auto y=[&](double v){return float(r.y+v*(r.height-1));};
 const auto db=[&](double v){return mpcui::dbToPlotRow(v,r,{6-f.settings.range,6});};
 constexpr auto primary = studio::mint, secondary = studio::caption;
 switch(f.mode){
 case AnalyzerMode::Spectrum:return f.emit(s,r,limit);
 case AnalyzerMode::RTA:
  for(unsigned i=0;i<f.rtaCount;++i)s.rect(x(double(i)/f.rtaCount),db(f.rta[i]),x((i+.85)/f.rtaCount),y(1),primary);
  break;
 case AnalyzerMode::Spectrogram:
  // Keep the 256-rectangle budget, preserving peaks within each cell.
  // Time runs right towards the present, log frequency grows upwards.
  for(unsigned a=0;a<f.historyCount;a+=2){
   const auto end=std::min(a+2,f.historyCount);
   for(unsigned i=0;i<64;i+=4){
    float peak=-std::numeric_limits<float>::infinity();
    for(unsigned age=a;age<end;++age){
     const auto& row=f.history[(f.historyWrite+31-age)%32];
     for(unsigned bin=i;bin<i+4;++bin)peak=std::max(peak,row[bin]);
    }
    const auto level=unsigned(std::clamp((peak+float(f.settings.range-6))/float(f.settings.range),0.f,1.f)*255);
    const auto warm = (level << 24) | ((level * 3 / 5) << 16) | ((level / 5) << 8) | 255u;
    const auto ice = ((level / 4) << 24) | (level << 16) | (level << 8) | 255u;
    const auto mono = (level << 24) | (level << 16) | (level << 8) | 255u;
    s.rect(x(1-end/32.),y(1-(i+4)/64.),x(1-a/32.),y(1-i/64.),f.settings.palette==1?ice:f.settings.palette==2?mono:warm);
   }
  }break;
 case AnalyzerMode::Waterfall:{
  const double decayPerRow=f.settings.decay*f.settings.historyRowSeconds(f.fs);
  // The write cursor points to the next free slot. Keep age zero in the
  // decimated display so a new capture appears immediately at full level.
  for(unsigned n=f.historyCount;n>0;--n){const unsigned a=n-1;if(a%4)continue;auto& row=f.history[(f.historyWrite+31-a)%32];for(unsigned i=1;i<64;++i){
   const auto ry=[&](float d){return y(.55*(1-std::clamp((d+float(f.settings.range-6-decayPerRow*a))/float(f.settings.range),0.f,1.f))+f.settings.angle*a/32.);};
   s.line(x((i-1)/63.),ry(row[i-1]),x(i/63.),ry(row[i]),1,primary);
  }}break;}
 case AnalyzerMode::Goniometer:
  for(unsigned i=1;i<f.left.size();++i){auto px=[&](unsigned j){return x(.5+.5*std::clamp((f.left[j]-f.right[j])*.5f,-1.f,1.f));};auto py=[&](unsigned j){return y(.5-.5*std::clamp((f.left[j]+f.right[j])*.5f,-1.f,1.f));};s.line(px(i-1),py(i-1),px(i),py(i),1,primary);}break;
 case AnalyzerMode::StereoFrequency:{
  std::array<float,128> scratch{};auto n=std::min(scratch.size(),limit);auto high=std::min(20000.,f.fs*.5);
  return mpcui::emitSpectrum(s,f.midDb.data(),f.bins,f.fs,20,high,r,{6-f.settings.range,6},{primary},n,scratch.data(),scratch.size(),limit)&&mpcui::emitSpectrum(s,f.sideDb.data(),f.bins,f.fs,20,high,r,{6-f.settings.range,6},{secondary},n,scratch.data(),scratch.size(),limit);}
 case AnalyzerMode::Waveform:
  for(unsigned i=1;i<f.left.size();++i){auto py=[&](float a,double center){return y(center-.24*std::clamp(a,-1.f,1.f));};s.line(x((i-1)/127.),py(f.left[i-1],.25),x(i/127.),py(f.left[i],.25),1,primary);s.line(x((i-1)/127.),py(f.right[i-1],.75),x(i/127.),py(f.right[i],.75),1,secondary);}break;
 }
 return !s.overflow;
}
}

#pragma once
#include <SDKAdapter/AnalyzerScene.h>
#include <limits>
namespace synthyboy::mpc {
// What EQ Match has and what it needs next, for the top right corner of the Analyzer page. Empty until the first capture.
inline std::string matchText(const AnalyzerFrame& f){
 const auto recording=[&](const char* what,unsigned frames){
  char b[64];std::snprintf(b,sizeof b,"MATCH  -  RECORDING %s  %.1f s",what,f.fs>0?frames*double(MatchWorkflow::hopSamples)/f.fs:0.);return std::string(b);
 };
 switch(f.matchStatus){
  case MatchStatus::Idle:return {};
  case MatchStatus::CapturingSource:return recording("THE SOURCE",f.matchSourceFrames);
  case MatchStatus::CapturingReference:return recording("THE REFERENCE",f.matchReferenceFrames);
  case MatchStatus::SourceReady:return "MATCH  -  SOURCE READY, RECORD THE REFERENCE";
  case MatchStatus::ReferenceReady:return "MATCH  -  REFERENCE READY, RECORD THE SOURCE";
  case MatchStatus::Ready:return "MATCH  -  READY TO GENERATE";
  case MatchStatus::Generated:return "MATCH  -  BANDS READY TO APPLY";
  case MatchStatus::Applied:return "MATCH  -  APPLIED";
  case MatchStatus::NoSignal:return "MATCH  -  TOO SHORT OR TOO QUIET, RECORD 1 s OR MORE";
  case MatchStatus::NoCapacity:return "MATCH  -  NOT ENOUGH FREE BANDS";
  case MatchStatus::Invalid:return "MATCH  -  NO RESULT, RECORD BOTH AGAIN";
  case MatchStatus::Conflict:return "MATCH  -  THE EQ CHANGED, GENERATE AGAIN";
 }
 return {};
}
// Compare overlay of the Spectrum view (analyzer_compare): the EQ Match captures. Reference = the captured reference levels, aligned to the live spectrum by their mean
// difference (the captures are a mean amplitude on a 64-point grid, the live display has its own scale); Difference = reference minus source on a +-24 dB scale around the middle.
template<class Scene> bool emitCompare(Scene& s,const AnalyzerFrame& f,mpcui::PlotRect r,std::size_t limit){
 const unsigned n=f.cmpCount;
 if(f.settings.compare==0||n<2||f.fs<=0||f.bins<2)return true;
 std::array<float,64> rows{};
 if(f.settings.compare==1){
  // The live spectrum carries the display tilt, so the reference gets the same. The captures are band means; one
  // live bin for each of the 64 points is enough for the mean offset.
  const auto reference=[&](std::size_t i){return double(f.cmpReference[i])+f.settings.tilt*std::log2(double(f.cmpFreq[i])/1000);};
  double offset=0;
  for(unsigned i=0;i<n;++i){const double idx=std::clamp(double(f.cmpFreq[i])/(f.fs*.5)*double(f.bins-1),0.,double(f.bins-1));const auto a=std::size_t(idx),b=std::min(a+1,f.bins-1);offset+=f.post[a]+(f.post[b]-f.post[a])*(idx-double(a))-reference(i);}
  offset/=n;
  const mpcui::PlotRange range{6-f.settings.range,6};
  if(!mpcui::emitCurve(s,r,range,{studio::amber,0,1.6f,false,0},n,rows.data(),rows.size(),limit,[&](std::size_t i){return reference(i)+offset;}))return false;
  s.text(r.x+10,r.y+34,13,"REFERENCE (level aligned)",studio::amber);
 }else{
  const mpcui::PlotRange range{-24,24};
  s.line(r.x,mpcui::dbToPlotRow(0,r,range),r.x+r.width-1,mpcui::dbToPlotRow(0,r,range),.8f,studio::axis);
  if(!mpcui::emitCurve(s,r,range,{studio::pink,0,1.6f,false,0},n,rows.data(),rows.size(),limit,[&](std::size_t i){return double(f.cmpReference[i])-double(f.cmpSource[i]);}))return false;
  s.text(r.x+10,r.y+34,13,"REFERENCE - SOURCE (+-24 dB, centre = 0)",studio::pink);
 }
 return !s.overflow;
}
// Offset of a waterfall row by age, as a fraction of the plot height. The front row's floor is at .55 and the largest depth setting is .5,
// so the oldest row stays inside the plot.
// The levels of a waterfall row span this part of the plot height: its dB scale belongs to the front row.
constexpr double waterfallFront=.55;
inline double waterfallDepth(const AnalyzerFrame& f,unsigned age)noexcept{return .9*f.settings.angle*age/double(AnalyzerFrame::historyRows);}
// Square scope centred in the plot, with room for the axis names above and below, so that a phase angle on the screen is the phase angle of the signal.
inline mpcui::PlotRect scopeSquare(const mpcui::PlotRect& r){const int side=std::max(2,std::min(r.width,r.height)-32);return {r.x+(r.width-side)/2,r.y+(r.height-side)/2,side,side};}
// Axes of a goniometer around (cx, cy): M upwards, S sideways, L and R on the diagonals. half: half side of the square, or the radius of the circle.
template<class Scene> void scopeAxes(Scene& s,float cx,float cy,float half,bool round,uint32_t axis,uint32_t text,uint32_t dim){
 const float d=round?half*.70710678f:half;
 s.line(cx-half,cy,cx+half,cy,.5f,axis);s.line(cx,cy-half,cx,cy+half,.5f,axis);
 s.line(cx-d,cy-d,cx+d,cy+d,.5f,axis);s.line(cx+d,cy-d,cx-d,cy+d,.5f,axis);
 s.text(cx-d-(round?16.f:18.f),cy-d+(round?0.f:12.f),14,"L",text);s.text(cx+d+(round?7.f:8.f),cy-d+(round?0.f:12.f),14,"R",text);
 s.text(cx-5,cy-half-5,13,"M",dim);s.text(cx-half-(round?14.f:18.f),cy+5,13,"S",dim);s.text(cx+half+(round?6.f:8.f),cy+5,13,"S",dim);
}
// Goniometer dots (Goniometer.h), oldest first and faint, newest last and bright.
template<class Scene> void emitScope(Scene& s,const AnalyzerFrame& f,float cx,float cy,float radius){
 const float zoom=f.scopeZoom();
 constexpr unsigned alphas[]={50,90,150,255};
 for(unsigned i=0;i<f.scopeCount;++i){
  const auto& p=f.scope[(f.scopeWrite+AnalyzerFrame::scopePoints-f.scopeCount+i)%AnalyzerFrame::scopePoints];
  const float px=cx+radius*std::clamp(p.x*zoom,-1.f,1.f),py=cy-radius*std::clamp(p.y*zoom,-1.f,1.f);
  s.rect(px-1,py-1,px+1,py+1,studio::alpha(studio::mint,alphas[i*4/f.scopeCount]));
 }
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
 case AnalyzerMode::Spectrogram:{
  // 48 x 32 cells stay within the 2048 operations of a scene; each keeps the peak of its rows and bins.
  // Time runs right towards the present, log frequency grows upwards.
  constexpr unsigned rows=AnalyzerFrame::historyRows,rowsPerCell=4,binsPerCell=2;
  for(unsigned a=0;a<f.historyCount;a+=rowsPerCell){
   const auto end=std::min(a+rowsPerCell,f.historyCount);
   for(unsigned i=0;i<64;i+=binsPerCell){
    float peak=-std::numeric_limits<float>::infinity();
    for(unsigned age=a;age<end;++age){
     const auto& row=f.history[age];
     for(unsigned bin=i;bin<i+binsPerCell;++bin)peak=std::max(peak,row[bin]);
    }
    const auto level=unsigned(std::clamp((peak+float(f.settings.range-6))/float(f.settings.range),0.f,1.f)*255);
    const auto warm = (level << 24) | ((level * 3 / 5) << 16) | ((level / 5) << 8) | 255u;
    const auto ice = ((level / 4) << 24) | (level << 16) | (level << 8) | 255u;
    const auto mono = (level << 24) | (level << 16) | (level << 8) | 255u;
    s.rect(x(1-end/double(rows)),y(1-(i+binsPerCell)/64.),x(1-a/double(rows)),y(1-i/64.),f.settings.palette==1?ice:f.settings.palette==2?mono:warm);
   }
  }break;
 }
 case AnalyzerMode::Waterfall:{
  // One polyline per eighth row, back to front, fading with age. The newest row is always one of them, so a new capture
  // appears immediately at full level.
  constexpr unsigned rows=AnalyzerFrame::historyRows;
  std::array<float,AnalyzerFrame::historyBands> line{};
  for(unsigned k=f.waterfallCount();k-->0;){
   const unsigned a=k*AnalyzerFrame::waterfallStep;
   const auto& row=f.waterfall[k];
   for(unsigned i=0;i<line.size();++i)line[i]=y(waterfallFront*(1-std::clamp((row[i]+float(f.settings.range-6))/float(f.settings.range),0.f,1.f))+waterfallDepth(f,a));
   if(s.curve(line.data(),int(line.size()),r.x,r.width)<0)return false;
   s.stroke(a?.5f:1.f,studio::alpha(primary,255-160*a/rows));
  }
  break;}
 case AnalyzerMode::Goniometer:{
  const auto q=scopeSquare(r);
  emitScope(s,f,q.x+(q.width-1)*.5f,q.y+(q.height-1)*.5f,(q.height-1)*.5f);
  break;}
 case AnalyzerMode::StereoFrequency:{
  std::array<float,128> scratch{};auto n=std::min(scratch.size(),limit);auto high=std::min(20000.,f.fs*.5);
  return mpcui::emitSpectrum(s,f.midDb.data(),f.bins,f.fs,20,high,r,{6-f.settings.range,6},{primary},n,scratch.data(),scratch.size(),limit)&&mpcui::emitSpectrum(s,f.sideDb.data(),f.bins,f.fs,20,high,r,{6-f.settings.range,6},{secondary},n,scratch.data(),scratch.size(),limit);}
 case AnalyzerMode::Waveform:{
  // Minimum to maximum envelope, newest at the right edge.
  if(f.waveCount<2)break;
  const int first=int(std::lround(x(1-(f.waveCount-1)/double(AnalyzerFrame::waveColumns-1))));
  std::array<float,AnalyzerFrame::waveColumns> top{},bottom{};
  for(int channel=0;channel<2;++channel){
   const double centre=channel?.75:.25;
   for(unsigned i=0;i<f.waveCount;++i){
    const auto& c=f.wave[(f.waveWrite+AnalyzerFrame::waveColumns-f.waveCount+i)%AnalyzerFrame::waveColumns];
    const auto row=[&](float v){return y(centre-.24*std::clamp(v,-1.f,1.f));};
    top[i]=row(channel?c.maxR:c.maxL)-.6f;bottom[i]=row(channel?c.minR:c.minL)+.6f;
   }
   s.band(top.data(),bottom.data(),int(f.waveCount),first,r.x+r.width-first,primary);
  }
  break;}
 }
 return !s.overflow;
}
}

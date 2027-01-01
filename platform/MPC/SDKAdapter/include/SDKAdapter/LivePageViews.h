#pragma once
#include <SDKAdapter/AnalyzerModes.h>
#include <SDKAdapter/LiveGraphTouch.h>
#include <SDKAdapter/BandPalette.h>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>
namespace synthyboy::mpc {
enum class LivePage {EQ,Dynamic,Analyzer,Stereo,Output};
// Drawing helpers of the revised designs (platform/MPC/UI/Screens/*/references/revised.png). Colours are 0xRRGGBBAA.
namespace live {
constexpr auto plotBg = studio::plot, frameLine = studio::border;
constexpr auto gridMajor = studio::alpha(studio::axis, 128), zeroLine = studio::axis;
constexpr auto white = studio::text, dim = studio::caption, mint = studio::mint;
constexpr auto amber = studio::amber, orange = studio::orange, green = studio::olive;
constexpr auto purple = studio::lavender, pink = studio::pink, red = studio::red, ink = studio::onBright;
inline uint32_t mix(uint32_t a,uint32_t b,double t){
 t=std::clamp(t,0.,1.);uint32_t out=0;
 for(int s=24;s>=0;s-=8)out|=uint32_t(std::lround(((a>>s)&255)*(1-t)+((b>>s)&255)*t))<<s;
 return out;
}
inline double levelDb(double a){return 20*std::log10(std::max(1e-15,a));}
// Post-EQ RMS of M=(L+R)/2 and S=(L-R)/2: their energies add up to half the energy of L and R. A mono signal reads its channel level.
inline std::pair<double,double> midSideDb(const DisplayTelemetry& d){
 const double side=std::clamp(d.sideFraction,0.,1.),energy=.5*(double(d.rms[2])*d.rms[2]+double(d.rms[3])*d.rms[3]);
 return {levelDb(std::sqrt((1-side)*energy)),levelDb(std::sqrt(side*energy))};
}
// Proportional font: about 0.56 em per character.
template<class S> void textC(S& s,float cx,float base,float size,const char* t,uint32_t c){s.text(cx-.28f*size*float(std::strlen(t)),base,size,t,c);}
template<class S> void textR(S& s,float right,float base,float size,const char* t,uint32_t c){s.text(right-.56f*size*float(std::strlen(t)),base,size,t,c);}
// Vertical level meter: a green LED column for the RMS that turns yellow near the top, continued by dim LEDs up to the peak, an orange line at
// the held peak and a red cap once the channel has clipped.
struct MeterLevel {const char* name;double rmsDb,peakDb,heldDb;bool clip;};
template<class S> void ledMeter(S& s,float x0,float y0,float x1,float y1,const MeterLevel& m,double floorDb=-60){
 const float height=y1-y0;
 const auto frac=[&](double db){return float(std::clamp((db-floorDb)/(-floorDb),0.,1.));};
 s.rect(x0,y0,x1,y1,studio::well);s.rect(x0,y0,x1,y0+height*.2f,studio::panel);
 for(float k=0;k<height;k+=3){
  const float f=k/height;if(f>frac(m.rmsDb)&&f>frac(m.peakDb))break;
  const auto color=f<.75f?mix(mint,green,f/.75):mix(green,amber,(f-.75)/.25);
  s.rect(x0+2,y1-k-3,x1-2,y1-k,f>frac(m.rmsDb)?mix(color,studio::well,.6):color);
 }
 if(const float held=frac(m.heldDb);held>0){const float py=y1-held*height;s.rect(x0+2,py-1.5f,x1-2,py+1.5f,m.clip?red:orange);}
 if(m.clip)s.rect(x0+1,y0,x1-1,y0+7,red);
 s.frame(x0-1,y0-1,x1+1,y1+1,1,frameLine);
}
// The boxed meter pair right of every graph, as high as the plot. Bar edges: meterTop / meterBottom.
inline bool inMeterPair(int w,int x)noexcept{return x>=w-92;}
// The louder of channels a and b of the display meters; one channel when both are the same.
inline MeterLevel meterLevel(const char* name,const DisplayTelemetry& d,std::size_t a,std::size_t b){
 if(!d.meterValid)return {name,-90,-90,-90,false};
 const auto db=[&](const auto& v){return levelDb(std::max(v[a],v[b]));};
 return {name,db(d.rms),db(d.peaks),db(d.held),d.clip[a]||d.clip[b]};
}
inline float meterTop(const mpcui::PlotRect& p){return p.y+24.f;}
inline float meterBottom(const mpcui::PlotRect& p){return p.y+p.height-6.f;}
template<class S> void meterPair(S& s,const mpcui::PlotRect& p,float w,const MeterLevel& a,const MeterLevel& b){
 s.rect(w-92,p.y,w-1,p.y+p.height,studio::panel);s.frame(w-92,p.y,w-1,p.y+p.height,1,studio::border);
 float x=w-86;
 for(const auto* m:{&a,&b}){
  textC(s,x+18.5f,p.y+17.f,15,m->name,white);
  ledMeter(s,x,meterTop(p),x+37,meterBottom(p),*m);
  x+=42;
 }
}
inline const char* freqLabel(double hz,char* buf,size_t n){if(hz>=1000)std::snprintf(buf,n,"%g",hz/1000),std::strncat(buf,"k",n-std::strlen(buf)-1);else std::snprintf(buf,n,"%.0f",hz);return buf;}
// Log-frequency grid (fine lines, brighter decades) and its labels under the plot. [low, high] is the visible window (zoom).
template<class S> void freqGrid(S& s,const mpcui::PlotRect& p,double high,float labelBase,float size=13,double low=20){
 char buf[24];
 const double span=std::log(high/low);
 const auto px=[&](double hz){return float(p.x+std::log(hz/low)/span*(p.width-1));};
 for(double decade:{1.,10.,100.,1000.,10000.})for(int m=1;m<10;++m){
  const double hz=decade*m;if(hz<low*.999||hz>high*1.001)continue;
  const bool major=m==1&&hz>=100;
  s.vline(px(hz),p.y,p.y+p.height,major?1.f:.5f,major?gridMajor:studio::grid);
 }
 // labels at 1-2-3-5 steps, as many as fit (at least 46 px apart)
 float lastRight=-1e9f;
 for(double decade:{1.,10.,100.,1000.,10000.})for(double m:{1.,2.,3.,5.,7.}){
  const double hz=decade*m;if(hz<low*.999||hz>high*1.001)continue;
  const float cx=px(hz);const char* t=freqLabel(hz,buf,sizeof buf);const float half=.28f*size*float(std::strlen(t));
  if(cx-half<lastRight+10)continue;
  textC(s,cx,labelBase,size,t,dim);lastRight=cx+half;
 }
}
// Curve with an optional gradient fill towards the baseline (strong at the extreme of the curve, fading to the line) and a soft glow. The glow is a wide
// feathered stroke under the crisp one (the CPU reference draws no bloom pass, a feathered stroke shows on both renderers). Scratch rows are caller-owned.
template<class S,class At> bool glowCurve(S& s,const mpcui::PlotRect& rect,const mpcui::PlotRange& range,std::size_t n,float* rows,At dbAt,uint32_t strokeRgba,float half,unsigned glowAlpha,bool fill=false,unsigned fillNear=0,unsigned fillFar=0,double baseDb=0){
 if(s.overflow||!mpcui::validPlot(rect,range)||n<2||!rows||!std::isfinite(half)||half<0)return false;   // half 0: fill only
 const float baseRow=mpcui::dbToPlotRow(baseDb,rect,range);float extreme=baseRow;
 for(std::size_t i=0;i<n;++i){
  const double db=dbAt(i);if(!std::isfinite(db))return false;
  rows[i]=mpcui::dbToPlotRow(db,rect,range);if(std::abs(rows[i]-baseRow)>std::abs(extreme-baseRow))extreme=rows[i];
 }
 const auto previous=s.clipBounds();
 s.clip(float(rect.x),float(rect.y),float(rect.x+rect.width),float(rect.y+rect.height));
 const bool ok=s.curve(rows,int(n),rect.x,rect.width)>=0;
 if(ok){
  const uint32_t rgb=strokeRgba&0xffffff00u;
  if(fill){if(std::abs(extreme-baseRow)>=1.f)s.fillGradient(baseRow,extreme,baseRow,rgb|fillNear,rgb|fillFar);else s.fill(baseRow,rgb|fillFar);}
  if(half>0){
   if(glowAlpha){s.style(14.f,true);s.stroke(half*3.5f,rgb|glowAlpha);}
   s.style(1.f,true);s.stroke(half,strokeRgba);s.style(1.f,false);
  }
 }
 s.clip(previous);
 return ok&&!s.overflow;
}
// Keyboard note guides (toolbar keyboard toggle or a chosen scale): a key strip at the foot of the plot, a line per note and the note names so that a band can be pulled
// exactly onto a note. Without a scale: a line per C and fainter lines per white key while they are at least 6 px apart; labels C, and every white key once a semitone is
// 24 px wide. With a scale (NoteScale.h): only the notes of the scale get lines, keys and names; the root is brighter. Every scale note is named where it stands: with the
// full name (A3) once a semitone is 24 px wide, else the root with its octave and the other notes by letter on two alternating rows so that the names do not overlap.
template<class S> void noteGuides(S& s,const mpcui::PlotRect& p,double low,double high,std::uint16_t scale=0,int root=0){
 const double span=std::log(high/low);
 const auto px=[&](double hz){return float(p.x+std::log(hz/low)/span*(p.width-1));};
 const double semitone=p.width*std::log(2.)/12/span;
 const bool fine=semitone>=6,named=semitone>=24;
 const float keyTop=p.y+p.height-14.f;
 char buf[8];
 int row=0;   // alternating label row of the scale notes
 for(int midi=0;midi<=140;++midi){   // every note of the plot: MIDI 0..127 stops at G9 (12.5 kHz), the graph goes to 20 kHz
  const double hz=440*std::pow(2.,(midi-69)/12.);if(hz<low||hz>high)continue;
  const int pc=midi%12;const bool black=pc==1||pc==3||pc==6||pc==8||pc==10;
  const bool member=inScale(scale,midi),isRoot=scale&&pc==root;
  const float x0=px(std::max(low,hz*std::pow(2.,-1/24.))),x1=px(std::min(high,hz*std::pow(2.,1/24.)));
  if(fine&&x1-x0>=3)s.rect(x0,keyTop,x1-.5f,p.y+p.height-1.f,scale?(isRoot?studio::greenDark:member?studio::selection:studio::well):black?studio::well:studio::border);
  bool line=false,label=false;
  if(scale){line=member&&(fine||isRoot);label=member;}
  else{line=pc==0||(fine&&!black);label=pc==0||(named&&!black);}
  if(line)s.vline(px(hz),p.y,keyTop,isRoot||(!scale&&pc==0)?.8f:.5f,isRoot?mint:scale?studio::greenDark:pc==0?studio::border:studio::grid);
  if(label){
   const bool full=!scale||named||isRoot;
   if(full)std::snprintf(buf,sizeof buf,"%s%d",rootNames[pc],midi/12-1);else std::snprintf(buf,sizeof buf,"%s",rootNames[pc]);
   const float y=keyTop-4-(scale&&!named?(isRoot?24.f:float(row)*12.f):0.f);   // roots on their own row above the two rows of the other notes
   if(scale&&!named&&!isRoot)row^=1;
   textC(s,px(hz),y,11,buf,isRoot?mint:scale?white:dim);   // scale notes are named in a light colour: the dim one is hard to read over the lines
  }
 }
}
// Horizontal dB lines every `step` dB with right-aligned labels at `labelRight`.
template<class S> void dbGrid(S& s,const mpcui::PlotRect& p,const mpcui::PlotRange& r,double step,float labelRight,bool signedLabels,float size=13){
 char buf[24];
 for(double db=std::ceil(r.bottomDb/step)*step;db<=r.topDb+1e-9;db+=step){
  const float y=mpcui::dbToPlotRow(db,p,r);
  s.line(p.x,y,p.x+p.width-1,y,db==0&&signedLabels?1.f:.5f,db==0&&signedLabels?zeroLine:studio::grid);
  if(signedLabels)std::snprintf(buf,sizeof buf,"%+.0f",db);else std::snprintf(buf,sizeof buf,"%.0f",db);
  if(db==0&&signedLabels)std::snprintf(buf,sizeof buf,"0");
  textR(s,labelRight,std::max(y+4,size-3),size,buf,white);   // the top label stays inside a picture whose plot starts at its edge
 }
}
template<class S,class=void> struct has_cell : std::false_type {};
template<class S> struct has_cell<S,std::void_t<decltype(std::declval<S&>().cellBegin(0.f,0.f,0.f,0.f)),decltype(std::declval<S&>().cellEnd())>> : std::true_type {};
template<class S> void beginCell(S& s,float x0,float y0,float x1,float y1){if constexpr(has_cell<S>::value)s.cellBegin(x0,y0,x1,y1);}
template<class S> void endCell(S& s){if constexpr(has_cell<S>::value)s.cellEnd();}
constexpr float outputMeterWidth=266;   // LEVELS and LIMITER GR boxes of the Output page
// A tap here clears the held maxima and the clip lamps: the meter box right of a graph, or the two meter boxes of the Output page.
inline bool onMeters(LivePage page,int w,int x)noexcept{
 return page==LivePage::Output?x<int(outputMeterWidth)||x>=w-1-int(outputMeterWidth):page!=LivePage::Stereo&&inMeterPair(w,x);
}
constexpr float boxGap=12;   // between the boxes of a page: EDGE of generate-eq-skin.py
// Mid-gray panel with a caption, as the boxes of the design.
// Square corners, like the panels of the skin below it: the host draws those as flat rectangles.
template<class S> void box(S& s,float x0,float y0,float x1,float y1,const char* caption){
 s.rect(x0,y0,x1,y1,studio::panel);s.frame(x0,y0,x1,y1,1,studio::border);
 if(caption&&*caption)s.text(x0+14,y0+22,15,caption,white);
}
}
// Side / mid ratio over log frequency. Points without signal have no width: the curve has a gap there instead of a made-up value.
// A point between two gaps is widened to its neighbours so that a single narrow tone stays visible.
template<class S> bool widthCurve(S& s,const mpcui::PlotRect& plot,const mpcui::PlotRange& range,const std::array<float,AnalyzerFrame::widthPoints>& width,uint32_t color,std::size_t limit){
 constexpr std::size_t n=AnalyzerFrame::widthPoints;
 std::array<float,n> value=width,rows{};
 for(std::size_t i=0;i<n;++i)if(width[i]<0)value[i]=i&&width[i-1]>=0?width[i-1]:i+1<n&&width[i+1]>=0?width[i+1]:-1.f;
 const auto px=[&](std::size_t i){return int(std::lround(double(i)*(plot.width-1)/double(n-1)));};
 for(std::size_t a=0;a<n;){
  if(value[a]<0){++a;continue;}
  std::size_t b=a+1;while(b<n&&value[b]>=0)++b;
  const mpcui::PlotRect part{plot.x+px(a),plot.y,px(b-1)-px(a)+1,plot.height};
  if(!mpcui::emitCurve(s,part,range,{color,studio::alpha(color,80),1.3f,true,0},b-a,rows.data(),rows.size(),limit,[&](std::size_t i){return double(value[a+i]);}))return false;
  a=b;
 }
 return true;
}
constexpr std::size_t gpu_vertex_budget=60000;   // gpu::kMaxVertices (65536) less the frame, text and axis curves
template<class Scene> bool emitLivePage(Scene& s,LivePage page,const AnalyzerFrame& f,int w,int h,std::size_t limit){
 using namespace live;
 const auto& d=f.display;
 const float x=24;
 if(page==LivePage::EQ||page==LivePage::Dynamic){
  if(!d.eqValid){s.text(x,56,18,page==LivePage::EQ?"EQ":"DYNAMIC",white);return !s.overflow;}
  const EQGraphGeometry geometry(w,h,d,page==LivePage::Dynamic);
  const auto& plot=geometry.plot;
  const auto& range=geometry.range;
  if(!mpcui::validPlot(plot,range)||DisplayTelemetry::curvePoints>limit||d.eqHighHz<=20||d.highHz<=d.lowHz||w<300)return false;
  const auto py=[&](double db){return mpcui::dbToPlotRow(db,plot,range);};
  char label[96];
  const auto selected=std::min(d.dynamicSlot,d.bands.size()-1);
  const auto& active=d.bands[selected];
  beginCell(s,0.f,0.f,float(w),float(h));
  s.rect(plot.x,plot.y,plot.x+plot.width,plot.y+plot.height,plotBg);
  const double dbStep=d.view.rangeDb<=6?2:d.view.rangeDb<=12?3:d.view.rangeDb<=18?6:10;
  dbGrid(s,plot,range,dbStep,plot.x-8,true);
  freqGrid(s,plot,geometry.high,plot.y+plot.height+19,13,geometry.low);
  if(d.view.keys||d.view.scaleMask)noteGuides(s,plot,geometry.low,geometry.high,d.view.scaleMask,d.view.scaleRoot);
  endCell(s);
  const bool split=!std::equal(d.eqLeft.begin(),d.eqLeft.end(),d.eqRight.begin(),[](double a,double b){return std::abs(a-b)<.05;});
  std::array<float,DisplayTelemetry::curvePoints> rows{},top{},bottom{};
  if(d.view.spectrum&&f.valid&&f.fs>0&&f.bins>=2&&f.bins<=f.pre.size()){
   const mpcui::PlotRange spectrum{6-f.settings.range,6};
   auto spectrumLine=[&](const auto& data,uint32_t color,uint32_t fill){
    return mpcui::emitSpectrum(s,data.data(),f.bins,f.fs,geometry.low,geometry.high,plot,spectrum,{color,fill,.9f,true,spectrum.bottomDb},256,rows.data(),rows.size(),limit);
   };
   if(f.settings.source!=2&&!spectrumLine(f.pre,studio::alpha(studio::caption, 156),studio::alpha(studio::caption, 60)))return false;
   if(f.settings.source!=1&&!spectrumLine(f.post,studio::alpha(mint, 192),studio::alpha(mint, 80)))return false;
  }
  if(d.spectralOn&&page==LivePage::Dynamic){
   // The threshold is in dBFS. The signed, measured STFT gains use the
   // graph's dB axis instead and are clipped to the current zoom window.
   if(d.spectral.fftSize){
    const float zero=py(0);
    for(std::size_t i=0;i<d.spectral.columns;++i){
     const float db=d.spectral.gainDb[i];
     if(!std::isfinite(db)||db==0)continue;
     const float left=geometry.x(d.spectral.edgeHz(i)),right=geometry.x(d.spectral.edgeHz(i+1));
     if(right<=left)continue;
     const float end=py(db);
     s.rect(left,std::min(zero,end),right-std::min(1.f,(right-left)*.1f),std::max(zero,end),studio::alpha(purple,180));
    }
   }
   const mpcui::PlotRange spectrum{6-f.settings.range,6};
   // The range the stage works in. An end at its limit is open and has no line.
   for(const auto [hz,low]:{std::pair{d.spectralLowHz,true},std::pair{d.spectralHighHz,false}}){
    if(low?hz<=dsp::spectral_parameters::lowHz_default:hz>=dsp::spectral_parameters::highHz_default)continue;
    const float x=std::clamp(float(geometry.x(hz)),float(plot.x),float(plot.x+plot.width));
    s.rect(low?plot.x:x,plot.y,low?x:plot.x+plot.width,plot.y+plot.height,studio::alpha(studio::well,150));
    s.rect(x-1,plot.y,x+1,plot.y+plot.height,studio::alpha(pink,160));
   }
   if(d.spectralDelta)textC(s,plot.x+plot.width*.5f,plot.y+20.f,14,"DELTA  -  YOU HEAR WHAT IS TAKEN OUT",amber);
   if(d.spectralAdaptive)s.text(plot.x+12,plot.y+(d.view.spectral?20.f:38.f),13,"SPECTRAL THRESHOLD: AUTO",studio::alpha(pink,230));
   else{
    // The line and the spectrum carry the same Analyzer tilt, so that a peak above the line is a peak that is processed.
    constexpr std::size_t points=129;
    std::array<float,points> line{},inner{},outer{};
    const auto thresholdDb=[&](std::size_t i){const double hz=geometry.low*std::pow(geometry.high/geometry.low,double(i)/(points-1));return d.spectralThresholdAt(hz)+f.settings.tilt*std::log2(std::max(hz,20.)/1000.);};
    for(std::size_t i=0;i<points;++i){
     const float a=mpcui::dbToPlotRow(thresholdDb(i),plot,spectrum),b=mpcui::dbToPlotRow(thresholdDb(i)+d.spectralRangeDb,plot,spectrum);
     inner[i]=std::min(a,b);outer[i]=std::max(a,b);
    }
    s.band(inner.data(),outer.data(),int(points),plot.x,plot.width,studio::alpha(pink,34));
    if(!glowCurve(s,plot,spectrum,points,line.data(),thresholdDb,studio::alpha(pink,230),1.2f,0))return false;
    s.text(plot.x+12,plot.y+38.f,13,"SPECTRAL THRESHOLD",studio::alpha(pink,230));   // the colour names the line; beside the line it ran into the band markers
   }
  }
  const auto n=DisplayTelemetry::curvePoints;
  // Vertex budget of the scene (65536): the thin glow lines of the bands are an extra and are dropped when many dynamic bands already fill it.
  std::size_t liveBands=0,dynamicBands=0;
  for(const auto& b:d.bands){liveBands+=b.enabled||b.dynamic;dynamicBands+=b.dynamic;}
  const bool thinLines=liveBands*512+dynamicBands*2048+liveBands*1536+6144<=gpu_vertex_budget;
  // A line along the band curve only where the band is not flat (a coloured line along 0 dB would hide the design's clean zero line): a band of the curve with zero height elsewhere.
  auto thinLine=[&](const auto& data,uint32_t rgba,float halfWidth,unsigned glowAlpha){
   if(!thinLines)return true;
   const auto previous=s.clipBounds();
   s.clip(float(plot.x),float(plot.y),float(plot.x+plot.width),float(plot.y+plot.height));
   for(int pass=0;pass<2;++pass){
    const float half=pass==0?halfWidth*3.f:halfWidth;
    for(std::size_t i=0;i<n;++i){const float row=py(data[i]);const bool flat=std::abs(data[i])<.25;top[i]=flat?row:row-half;bottom[i]=flat?row:row+half;}
    s.band(top.data(),bottom.data(),int(n),plot.x,plot.width,pass==0?studio::alpha(rgba,glowAlpha):rgba);
   }
   s.clip(previous);
   return !s.overflow;
  };
  auto drawBand=[&](std::size_t slot){
   const auto& band=d.bands[slot];const bool focus=slot==selected;
   if(!band.enabled&&!band.dynamic)return true;
   const auto color=bandRgba(slot);
   if(band.dynamic){
    for(std::size_t i=0;i<n;++i){const auto a=py(band.base[i]),b=py(band.range[i]);top[i]=std::min(a,b);bottom[i]=std::max(a,b);}
    s.band(top.data(),bottom.data(),int(n),plot.x,plot.width,studio::alpha(color,focus?110:55));
    if(!glowCurve(s,plot,range,n,rows.data(),[&](auto i){return band.range[i];},studio::alpha(color,focus?200:110),.7f,0))return false;
   }
   // gradient fill towards the 0 dB line (strong at the extreme of the band, fading to the line), then the soft-glow coloured curve
   if(!glowCurve(s,plot,range,n,rows.data(),[&](auto i){return band.base[i];},color,0,0,true,focus?215:165,6))return false;
   if(!thinLine(band.base,studio::alpha(color,focus?255:225),focus?1.5f:1.1f,focus?70:40))return false;
   return !band.dynamic||glowCurve(s,plot,range,n,rows.data(),[&](auto i){return band.live[i];},color,focus?1.8f:1.2f,focus?50:0);
  };
  for(std::size_t slot=0;slot<d.bands.size();++slot)if(slot!=selected&&!drawBand(slot))return false;
  if(!drawBand(selected))return false;
  if(split&&!glowCurve(s,plot,range,n,rows.data(),[&](auto i){return d.eqRight[i];},purple,1.2f,0))return false;
  if(!glowCurve(s,plot,range,n,rows.data(),[&](auto i){return d.eqLeft[i];},white,1.5f,48))return false;
  s.frame(plot.x,plot.y,plot.x+plot.width,plot.y+plot.height,1,frameLine);
  // LiveGraphTouch uses the same center as the numbered node and includes its halo.
  auto marker=[&](std::size_t slot){
   const auto& band=d.bands[slot];const bool focus=slot==selected;
   if(!band.present||(!focus&&!band.enabled&&!band.dynamic)||band.frequency<=0||!geometry.visible(band.frequency))return;
   const float xx=geometry.markerX(band.frequency);
   const float yy=geometry.markerY(band.markerDb);
   const bool on=band.enabled||band.dynamic;
   const bool multi=d.view.multi&&((d.view.selected>>slot)&1u);
   const uint32_t color=on?bandRgba(slot):studio::muted;
   const float radius=focus?15.f:13.f;
   s.disc(xx,yy,radius+9,studio::alpha(color,focus?70:38));   // soft halo
   if(focus||multi)s.disc(xx,yy,radius+4,multi?mint:white);
   s.disc(xx,yy,radius+2,white);                   // thin light rim, as the design
   s.disc(xx,yy,radius,mix(color,0x000000ffu,.18));
   s.disc(xx,yy-1,radius-3,color);
   std::snprintf(label,sizeof label,"%zu",slot+1);
   textC(s,xx,yy+5,focus?16.f:15.f,label,on?ink:white);   // dark ink on the bright Studio band accents
  };
  for(std::size_t slot=0;slot<d.bands.size();++slot)if(slot!=selected)marker(slot);
  marker(selected);
  if(active.present&&(active.enabled||active.dynamic)&&active.frequency>0&&geometry.visible(active.frequency)){
   const auto yy=geometry.markerY(active.markerDb);
   if(active.hasQ(page==LivePage::Dynamic)){
    const auto xx=geometry.qX(active.frequency);
    s.line(geometry.markerX(active.frequency),yy,xx,yy,.8f,white);
    s.rect(xx-10,yy-9,xx+10,yy+9,studio::selection);textC(s,xx,yy+5,12,"Q",white);
   }
   if(active.dynamic){
    const auto rx=geometry.rangeX(active.frequency),ry=geometry.rangeY(active.markerDb,active.rangeDb);
    s.line(rx,yy,rx,ry,.8f,amber);s.rect(rx-8,ry-6,rx+8,ry+6,amber);
   }
  }
  if(page==LivePage::EQ&&active.present&&(active.enabled||active.dynamic)&&active.frequency>0){
   const float rx=float(plot.x+10),ry=float(plot.y+8);
   const auto note=bandNote(active);const float box=note.empty()?24.f:42.f;
   s.rrect(rx,ry,rx+228.f,ry+box,5.f,studio::panel);
   s.rrect(rx,ry,rx+228.f,ry+box,5.f,studio::border,1.f);
   if(!note.empty())s.text(rx+22.f,ry+33.5f,12.f,note.c_str(),amber);
   s.disc(rx+12.f,ry+12.f,4.f,bandRgba(selected));
   s.text(rx+22.f,ry+16.5f,12.f,bandReadout(selected,active).c_str(),white);
  }
  if(d.view.sketch){
   if(d.view.freeBands)std::snprintf(label,sizeof label,"DRAW THE CURVE  -  %u FREE BAND%s",d.view.freeBands,d.view.freeBands==1?"":"S");
   else std::snprintf(label,sizeof label,"NO FREE BAND  -  RESET ONE FIRST");
   const float cx=plot.x+plot.width/2.f,cy=plot.y+plot.height-24.f;
   s.rrect(cx-170,cy-16,cx+170,cy+12,5.f,studio::panel);s.rrect(cx-170,cy-16,cx+170,cy+12,5.f,studio::border,1.f);
   textC(s,cx,cy+3,14,label,d.view.freeBands?white:amber);
  }
  // IN / OUT meters: the louder channel of the pre and post pairs
  meterPair(s,plot,float(w),meterLevel("IN",d,0,1),meterLevel("OUT",d,2,3));
  if(page==LivePage::Dynamic){
   // Gain column between the graph and the meters (design: GAIN REDUCTION, mint LED bar). Its scale ends at the largest Range (30 dB)
   // and has the sign of the band's Range: a positive Range raises the band, so the column counts up.
   const float gx0=w-115.f,gx1=w-104.f,top0=meterTop(plot),bottom0=meterBottom(plot);
   const auto gain=d.gainColumn(active.rangeDb);const int sign=gain.sign;
   constexpr int scaleDb=int(dsp::dynamic_parameters::rangeMax);
   textC(s,(gx0+gx1)/2,plot.y+16.f,12,sign>0?"UP":"GR",amber);
   s.rect(gx0,top0,gx1,bottom0,studio::well);
   for(int db=0;db<=scaleDb;db+=6){const float yy=top0+(bottom0-top0)*float(db)/float(scaleDb);std::snprintf(label,sizeof label,db?"%+d":"%d",sign*db);textR(s,gx0-3,std::min(yy+4,bottom0),11,label,dim);}
   if(gain.active){
    const double gr=std::clamp(sign*gain.db,0.,double(scaleDb))/scaleDb;
    for(float k=0;k<float(gr)*(bottom0-top0);k+=4)s.rect(gx0+2,top0+k,gx1-2,std::min(top0+k+3,bottom0),mix(mint,amber,k/(bottom0-top0)*2));
    std::snprintf(label,sizeof label,"%+.1f dB",shownDb(gain.db));textR(s,plot.x+plot.width-8,plot.y+20.f,15,label,amber);
    if(!d.view.spectral){std::snprintf(label,sizeof label,"DETECTOR %+.0f dB   THRESHOLD %+.0f dB",d.detectorDb<-200?-200.:d.detectorDb,d.thresholdDb);s.text(plot.x+12,plot.y+20.f,13,label,dim);}
   }else if(d.view.spectral)s.text(plot.x+12,plot.y+20.f,14,"Spectral Dynamics is off",dim);
   else s.text(plot.x+12,plot.y+20.f,14,dsp::dynamicType(active.type)?"Band has no dynamic processing":"Only Bell, shelves and Tilt Shelf have dynamics",dim);
   s.frame(gx0-1,top0-1,gx1+1,bottom0+1,1,frameLine);
  }
  return !s.overflow;
 }
 if(page==LivePage::Stereo){
  // No signal: the whole page stays drawn (empty goniometer, grid, scales, empty bars) with a dim note, it never disappears.
  const bool idle=!d.stereoValid;
  char buf[64];
  // goniometer
  const float side=298;   // both outer boxes
  box(s,0,0,side,h-1.f,"STEREO IMAGE (GONIOMETER)");
  const float cx=side/2,cy=h*.5f+12,radius=std::min(108.f,(h-72)*.5f);
  s.arc(cx,cy,radius,0,6.2831853f,1.f,studio::border);
  scopeAxes(s,cx,cy,radius,true,studio::border,white,dim);
  if(idle)textC(s,cx,cy+radius*.5f,14,"No stereo signal",dim);
  if(f.valid&&!idle){
   emitScope(s,f,cx,cy,radius*.9f);
   if(f.scopeZoom()>1.05f){std::snprintf(buf,sizeof buf,"x%.1f",f.scopeZoom());textR(s,286,h-12.f,13,buf,dim);}
  }
  // frequency stereo analysis: side / mid amplitude ratio per frequency (100 % = side as loud as mid)
  const float fx0=side+boxGap,fx1=w-1.f-side-boxGap;
  box(s,fx0,0,fx1,h-1.f,"FREQUENCY STEREO ANALYSIS");
  const mpcui::PlotRect plot{int(fx0)+66,34,int(fx1-fx0)-84,h-124};
  const mpcui::PlotRange range{0,AnalyzerFrame::widthMax};
  if(plot.width>2&&mpcui::validPlot(plot,range)){
   s.rect(plot.x,plot.y,plot.x+plot.width,plot.y+plot.height,plotBg);
   for(int pct=0;pct<=200;pct+=50){const float yy=mpcui::dbToPlotRow(pct,plot,range);s.line(plot.x,yy,plot.x+plot.width-1,yy,pct==100?1.f:.5f,pct==100?studio::axis:studio::grid);std::snprintf(buf,sizeof buf,"%d%%",pct);textR(s,plot.x-8,yy+4,13,buf,white);}
   freqGrid(s,plot,std::min(20000.,f.fs*.5),plot.y+plot.height+17);
   if(f.valid&&!idle&&f.fs>0&&!widthCurve(s,plot,range,f.width,pink,limit))return false;
   s.frame(plot.x,plot.y,plot.x+plot.width,plot.y+plot.height,1,frameLine);
  }
  // phase correlation scale
  const float sy=h-30.f;   // clear of the frequency labels above and inside the box with its own scale
  s.text(fx0+14,sy-8,14,"PHASE CORRELATION",white);
  const float bx0=fx0+180,bx1=fx1-120;
  for(int k=0;k<40;++k){const float t=k/40.f;s.rect(bx0+(bx1-bx0)*t,sy-20,bx0+(bx1-bx0)*(t+1.f/40),sy-4,mix(red,mint,t<.5f?t*.8:.4+(t-.5)*1.2));}
  const float mx=bx0+(bx1-bx0)*float((std::clamp(d.correlation,-1.,1.)+1)/2);
  s.rect(mx-2,sy-24,mx+2,sy,white);
  for(int k=0;k<5;++k){std::snprintf(buf,sizeof buf,"%+.1f",-1+k*.5);textC(s,bx0+(bx1-bx0)*k/4,sy+16,12,buf,dim);}
  std::snprintf(buf,sizeof buf,"%+.2f",d.correlation);s.text(bx1+16,sy-4,18,buf,white);
  // mid / side levels
  const float mx0=fx1+boxGap+14;
  box(s,fx1+boxGap,0,w-1.f,h-1.f,"MID / SIDE LEVELS");
  const double sideF=std::clamp(d.sideFraction,0.,1.),midF=1-sideF;
  const auto levels=midSideDb(d);
  const double midDb=idle?-60.:std::max(-60.,levels.first),sideDb=idle?-60.:std::max(-60.,levels.second);
  const float by0=40,by1=h-52.f;
  for(int k=0;k<2;++k){
   const float bx=mx0+k*54;const double frac=std::clamp((k==0?midDb:sideDb)/60+1,0.,1.);
   s.rect(bx,by0,bx+44,by1,studio::well);s.rect(bx,by1-float(frac)*(by1-by0),bx+44,by1,k==0?mint:pink);s.frame(bx-1,by0-1,bx+45,by1+1,1,frameLine);
   textC(s,bx+22,h-28.f,14,k==0?"MID":"SIDE",white);
  }
  const float rx=mx0+124;
  std::snprintf(buf,sizeof buf,"MID  %+.1f dB",shownDb(midDb));s.text(rx,56,14,buf,white);
  std::snprintf(buf,sizeof buf,"SIDE  %+.1f dB",shownDb(sideDb));s.text(rx,112,14,buf,white);
  if(midDb>-60||sideDb>-60)std::snprintf(buf,sizeof buf,"M:S  %.0f : %.0f",100*midF,100*sideF);else std::snprintf(buf,sizeof buf,"M:S  -");s.text(rx,168,14,buf,white);
  return !s.overflow;
 }
 if(page==LivePage::Output){
  if(!d.meterValid){s.text(x,56,18,"No audio data",white);return !s.overflow;}
  char buf[64];
  // LEVELS: IN L/R and OUT L/R peak meters with a dBFS scale
  const float side=outputMeterWidth;   // both outer boxes
  box(s,0,0,side,h-1.f,"LEVELS");
  const float my0=52,my1=h-46.f;
  const mpcui::PlotRect scale{58,int(my0),180,int(my1-my0)};
  const mpcui::PlotRange sr{-60,0};
  for(int db=0;db>=-60;db-=12){const float yy=mpcui::dbToPlotRow(db,scale,sr);std::snprintf(buf,sizeof buf,"%d",db);textR(s,50,yy+4,12,buf,dim);}
  textC(s,110,44,13,"IN",white);textC(s,196,44,13,"OUT",white);
  for(unsigned i=0;i<4;++i){
   const float bx=72+i*34+(i>=2?16:0);
   ledMeter(s,bx,my0,bx+26,my1,meterLevel("",d,i,i));
  }
  for(unsigned i:{0u,2u}){   // the highest peak since the last reset
   const double v=levelDb(std::max(d.maximum[i],d.maximum[i+1]));
   if(v<=-100)std::snprintf(buf,sizeof buf,"-inf");else std::snprintf(buf,sizeof buf,"%+.1f",v);
   textC(s,i?196.f:110.f,h-20.f,13,buf,d.clip[i]||d.clip[i+1]?red:white);
  }
  // OUTPUT SPECTRUM (POST)
  const float sx0=side+boxGap,sx1=w-1.f-side-boxGap;
  box(s,sx0,0,sx1,h-1.f,"OUTPUT SPECTRUM (POST)");
  const mpcui::PlotRect plot{int(sx0)+58,38,int(sx1-sx0)-76,h-90};
  const mpcui::PlotRange range{6-f.settings.range,6};
  if(plot.width>2&&mpcui::validPlot(plot,range)&&f.fs>0){
   const double high=std::min(20000.,f.fs*.5);
   s.rect(plot.x,plot.y,plot.x+plot.width,plot.y+plot.height,plotBg);
   dbGrid(s,plot,range,12,plot.x-8,false);
   freqGrid(s,plot,high,plot.y+plot.height+18);
   if(f.valid){
    std::array<float,256> rows{};
    if(!mpcui::emitSpectrum(s,f.post.data(),f.bins,f.fs,20,high,plot,range,{mint,studio::alpha(mint,70),1.1f,true,range.bottomDb},256,rows.data(),rows.size(),limit))return false;
    if(f.settings.peakHold&&!mpcui::emitSpectrum(s,f.postPeak.data(),f.bins,f.fs,20,high,plot,range,{studio::alpha(mint,120)},256,rows.data(),rows.size(),limit))return false;
   }
   s.frame(plot.x,plot.y,plot.x+plot.width,plot.y+plot.height,1,frameLine);
  }
  // LIMITER gain reduction: 0 .. -24 dB column
  box(s,sx1+boxGap,0,w-1.f,h-1.f,"LIMITER GR");
  const float gy0=52,gy1=h-46.f,gx0=sx1+boxGap+50;
  const mpcui::PlotRect gr{int(gx0),int(gy0),30,int(gy1-gy0)};
  const mpcui::PlotRange gRange{-24,0};
  for(int db=0;db>=-24;db-=6){const float yy=mpcui::dbToPlotRow(db,gr,gRange);std::snprintf(buf,sizeof buf,"%d",db);textR(s,gx0-8,yy+4,12,buf,dim);}
  s.rect(gx0,gy0,gx0+30,gy1,studio::well);
  const double red=std::clamp(-std::min(0.,d.limiterDb),0.,24.)/24;
  s.rect(gx0+2,gy0,gx0+28,gy0+float(red)*(gy1-gy0),mix(mint,amber,red*2));
  s.frame(gx0-1,gy0-1,gx0+31,gy1+1,1,frameLine);
  s.text(gx0+54,gy0+30,14,"GAIN REDUCTION",dim);
  std::snprintf(buf,sizeof buf,"%+.1f dB",shownDb(d.limiterDb));s.text(gx0+54,gy0+66,26,buf,amber);
  std::snprintf(buf,sizeof buf,"MAX  %+.1f dB",shownDb(d.limiterMaxDb));s.text(gx0+54,gy0+96,14,buf,white);
  if(d.limiterMaxDb<0){const float yy=mpcui::dbToPlotRow(std::max(d.limiterMaxDb,-24.),gr,gRange);s.rect(gx0+2,yy-1.5f,gx0+28,yy+1.5f,orange);}
  s.text(gx0+54,gy1,12,"Tap to reset",dim);
  return !s.overflow;
 }
 return false;
}
}

#include <SDKAdapter/AnalyzerModes.h>
#include <SDKAdapter/LivePageViews.h>
#include <cstdlib>
#include <cmath>
#include <array>
struct Source {
 unsigned packets=0,limit=32;
 double frequency=1000,right=0;   // right: level of the right channel relative to the left one
 bool leftOn=true;
 bool pollAnalyzer(synthyboy::plugin::AnalyzerPacket& p){
  if(packets==limit)return false;
  p.firstSample=packets++*p.frames;
  for(std::size_t i=0;i<p.frames;++i){
   const auto x=std::sin(2*3.141592653589793*frequency*(p.firstSample+i)/48000.);
   if(leftOn){p.preL[i]=static_cast<float>(x*.5);p.postL[i]=static_cast<float>(x*.25);}
   p.preR[i]=static_cast<float>(x*.5*right);p.postR[i]=static_cast<float>(x*.25*right);
  }
  return true;
 }
};
struct Scene {
 bool overflow=false;unsigned strokes=0;std::array<float,4> bounds{};
 unsigned lines=0,rects=0,curves=0;
 float oldest=0,newest=0,top=0,firstRow=0,lastRow=0;   // top: highest point of the last curve
 std::array<float,4> firstCell{},lastCell{};
 std::uint32_t firstColour=0;
 void line(float,float,float,float,float,std::uint32_t){++lines;}
 void band(const float*,const float*,int,int,int,std::uint32_t){}
 void rect(float a,float b,float c,float d,std::uint32_t colour){
  lastCell={a,b,c,d};
  if(!rects++){firstCell=lastCell;firstColour=colour;}
 }
 const auto& clipBounds()const{return bounds;}
 void clip(float a,float b,float c,float d){bounds={a,b,c,d};}
 void clip(const std::array<float,4>& b){bounds=b;}
 int curve(const float* p,int n,int,int){if(!curves++)oldest=p[0];newest=p[0];top=*std::min_element(p,p+n);firstRow=p[0];lastRow=p[n-1];for(int i=0;i<n;++i)if(!std::isfinite(p[i]))return -1;return 0;}
 void stroke(float,std::uint32_t){++strokes;}
 void fill(float,std::uint32_t){}
};
int main(){
 synthyboy::mpc::AnalyzerScene analyzer;Source source;Scene scene;
 if(!analyzer.configure(48000)||analyzer.emit(scene,{0,0,800,400},256))return 1;
 if(analyzer.drain(source,8)!=8||analyzer.ready())return 2;
 if(analyzer.drain(source,24)!=24||!analyzer.ready()||analyzer.frame()!=4096)return 3;
 if(!analyzer.emit(scene,{0,0,800,400},256)||scene.strokes!=2)return 4;
 auto cfg=synthyboy::mpc::AnalyzerSettings{};cfg.freeze=true;cfg.tilt=3;cfg.range=60;cfg.peakHold=true;
 if(!analyzer.settings(cfg)||!(analyzer.snapshot().settings==cfg)||analyzer.settings(cfg))return 6;
 auto frozen=analyzer.snapshot();if(frozen.sequence!=4096||!frozen.valid)return 7;
 analyzer.reset();if(analyzer.ready()||analyzer.emit(scene,{0,0,800,400},256))return 5;
 for(unsigned n:{1024u,2048u,4096u,8192u}){
  cfg.freeze=false;cfg.peakHold=false;cfg.fftSize=n;
  if(!analyzer.settings(cfg)||analyzer.ready())return 8;
  Source tone;tone.limit=n/128;
  if(analyzer.drain(tone,tone.limit)!=tone.limit||!analyzer.ready())return 9;
  auto f=analyzer.snapshot();
  if(f.bins!=n/2+1||f.sequence!=n||f.settings.fftSize!=n)return 10;
  auto peak=std::max_element(f.pre.begin(),f.pre.begin()+f.bins);
  const double hz=(peak-f.pre.begin())*48000./n;
  if(std::abs(hz-1000)>48000./n)return 11;
  if(!analyzer.emit(scene,{0,0,800,400},256))return 12;
 }
 cfg.fftSize=1234;if(analyzer.settings(cfg)||analyzer.snapshot().settings.fftSize!=8192)return 13;
 cfg.fftSize=2048;cfg.tilt=0;
 for(auto window:{synthyboy::dsp::WindowFunction::Rectangular,synthyboy::dsp::WindowFunction::Hann,synthyboy::dsp::WindowFunction::Hamming,synthyboy::dsp::WindowFunction::Blackman}){
  cfg.window=window;if(!analyzer.settings(cfg)||analyzer.ready())return 14;
  Source tone;tone.frequency=48000.*32/2048;tone.limit=16;
  analyzer.drain(tone,16);auto f=analyzer.snapshot();
  if(!f.valid||f.settings.window!=window||std::abs(f.pre[32]-20*std::log10(.5))>.01)return 15;
  if(window==synthyboy::dsp::WindowFunction::Rectangular&&f.pre[31]>-100)return 16;
  if(window==synthyboy::dsp::WindowFunction::Hann&&std::abs(f.pre[31]-20*std::log10(.25))>.01)return 17;
 }
 {
  // The scope keeps every fourth sample of the last 4096 and the envelope one column per packet; a quiet signal is enlarged.
  Source tone;tone.limit=64;analyzer.reset();analyzer.drain(tone,64);const auto f=analyzer.snapshot();
  if(f.scopeCount!=synthyboy::mpc::AnalyzerFrame::scopePoints||f.waveCount!=64||f.waveWrite!=64)return 29;
  float peak=0;for(unsigned i=0;i<64;++i)peak=std::max(peak,f.wave[i].maxL);
  if(std::abs(peak-.25f)>1e-3f||std::abs(f.scopePeak-.125f)>1e-3f||std::abs(f.scopeZoom()-7.2f)>.1f)return 30;
  const auto oldest=f.scope[f.scopeWrite];const float expected=float(.125*std::sin(2*3.141592653589793*1000*4096/48000.));   // the tone is in the left channel
  if(std::abs(oldest.x+expected)>1e-5f||std::abs(oldest.y-expected)>1e-5f)return 31;
 }
 {
  // A tone in the right channel only, between two plotted points: every view shows it at its level.
  using namespace synthyboy::mpc;
  auto view=AnalyzerSettings{};view.source=2;view.range=120;
  for(unsigned n:{2048u,8192u}){
   AnalyzerScene stereo;Source tone;tone.leftOn=false;tone.right=1;tone.limit=n/128;
   tone.frequency=std::round(10100*n/48000.)*48000/n;view.fftSize=n;   // on a bin, so that the level is exact
   if(!stereo.configure(48000)||!stereo.settings(view))return 40;
   stereo.drain(tone,tone.limit);auto f=stereo.snapshot();
   const double level=20*std::log10(.25);
   const synthyboy::mpcui::PlotRect plot{0,0,800,1201};   // 10 rows per dB, +6 dB at the top
   Scene drawn;if(!f.emit(drawn,plot,256)||std::abs(drawn.top-.5f-10*(6-level))>.1)return 41;
   if(f.historyCount!=1||std::abs(*std::max_element(f.history[0].begin(),f.history[0].end())-level)>.01)return 42;
   if(f.waterfallCount()!=1||f.waterfall[0]!=f.history[0])return 43;
   if(std::abs(*std::max_element(f.rta.begin(),f.rta.begin()+f.rtaCount)-level)>.01)return 44;   // a sine reads its peak level, as in Spectrum
   // One channel is as much Side as Mid, each at half the amplitude. Without signal there is no width.
   const auto bin=std::size_t(std::lround(tone.frequency*n/48000));
   if(std::abs(f.midDb[bin]-level+6.02)>.01||std::abs(f.sideDb[bin]-level+6.02)>.01)return 45;
   const auto point=std::size_t(std::lround(std::log(tone.frequency/20)/std::log(1000.)*(f.widthPoints-1)));
   if(std::abs(f.width[point]-100)>.01||f.width[20]>=0||f.width.back()>=0)return 46;
   Scene curve;if(!widthCurve(curve,plot,{0,200},f.width,0xffffffffu,256)||curve.curves!=1)return 47;
  }
  AnalyzerScene side;Source tone;tone.right=-1;tone.limit=16;
  if(!side.configure(48000)||side.drain(tone,16)!=16)return 48;
  const auto f=side.snapshot();
  if(*std::max_element(f.width.begin(),f.width.end())!=float(AnalyzerFrame::widthMax))return 49;
 }
 {
  // The Compare reference turns with the display tilt: the same material lies on the live spectrum at both ends.
  using namespace synthyboy::mpc;
  auto f=std::make_unique<AnalyzerFrame>();f->fs=48000;f->bins=4097;f->settings.tilt=4.5;f->settings.compare=1;f->settings.range=120;
  const auto material=[](double hz){return -30-3*std::log2(hz/1000);};
  for(std::size_t k=0;k<f->bins;++k){const double hz=std::max(1.,double(k))*48000/8192;f->post[k]=material(hz)+4.5*std::log2(hz/1000);}
  f->cmpCount=64;for(unsigned i=0;i<64;++i){f->cmpFreq[i]=float(20*std::pow(1000.,i/63.));f->cmpReference[i]=float(material(f->cmpFreq[i])-12);}
  struct TextScene:Scene{void text(float,float,float,const char*,std::uint32_t){}} s;
  if(!emitCompare(s,*f,{0,0,800,1201},256))return 50;
  const auto row=[&](double hz){return 10*(6-material(hz)-4.5*std::log2(hz/1000))+.5;};
  if(std::abs(s.firstRow-row(20))>1.5||std::abs(s.lastRow-row(20000))>1.5)return 51;
 }
 cfg.window=static_cast<synthyboy::dsp::WindowFunction>(99);if(analyzer.settings(cfg))return 18;
 using namespace synthyboy::mpc;
 auto frame=std::make_unique<AnalyzerFrame>();
 analyzer.snapshotInto(*frame);
 if(!frame->historyCount)return 19;
 cfg=frame->settings;
 cfg.speed=.25;
 if(!analyzer.settings(cfg)||!analyzer.ready())return 20;
 analyzer.snapshotInto(*frame);
 if(frame->historyCount)return 21;
 // At quarter speed each row covers four hops (1024 samples at 8192-pt FFT). Nine rows draw ages eight and zero, from back to front, and the
 // older one has decayed for eight rows.
 {
  Source tone;cfg.decay=60;cfg.angle=.4;cfg.fftSize=8192;
  tone.limit=8192/128+9*(4*cfg.hop()/128);
  AnalyzerScene slow;if(!slow.configure(48000)||!slow.settings(cfg))return 21;
  slow.drain(tone,tone.limit);slow.snapshotInto(*frame);
  if(frame->historyCount!=9||frame->waterfallCount()!=2)return 21;
  const auto peak=[](const auto& row){return *std::max_element(row.begin(),row.end());};
  if(std::abs(peak(frame->waterfall[0])-peak(frame->history[0]))>1e-4||std::abs(peak(frame->history[8])-peak(frame->waterfall[1])-60*8*4*cfg.hop()/48000.)>.001)return 22;
 }
 frame->mode=AnalyzerMode::Waterfall;
 frame->settings.range=60;frame->settings.angle=.4;
 frame->waterfall[1].fill(-22);scene.curves=0;frame->waterfall[0].fill(6);
 if(!emitAnalyzerMode(scene,*frame,{0,0,321,321},256)||scene.curves!=2)return 22;
 const double expected=320*(.55*28/60+.9*.4*8/192);
 if(std::abs(scene.oldest-expected)>.001||scene.newest!=0)return 23;
 // The largest depth keeps the oldest row, at the floor level, inside the plot.
 frame->settings.angle=.5;
 if(.55+waterfallDepth(*frame,AnalyzerFrame::historyRows)>1+1e-9)return 90;
 // Four time rows per cell, two frequency bins. Keep peaks from the
 // older row and clip the oldest partial cell to its single time interval.
 frame->mode=AnalyzerMode::Spectrogram;
 frame->historyCount=6;frame->settings.palette=2;scene.rects=0;
 for(auto& row:frame->history)row.fill(-100);
 frame->history[0][1]=6;
 if(!emitAnalyzerMode(scene,*frame,{0,0,321,321},256)||scene.rects!=64)return 24;
 if(scene.firstCell!=std::array<float,4>{float(320*(1-4/192.)),310,320,320}||scene.firstColour!=0xffffffffu)return 25;
 if(scene.lastCell!=std::array<float,4>{310,0,float(320*(1-4/192.)),10})return 26;
 {
  struct CellScene{
   bool overflow=false;
   int cellBegins=0,cellEnds=0,liveOps=0;
   bool inCell=false,clipInCell=false,clearInCell=false,cellAfterLive=false;
   std::array<float,4> clipState{};
   void cellBegin(float,float,float,float){if(liveOps>0)cellAfterLive=true;inCell=true;++cellBegins;}
   void cellEnd(){inCell=false;++cellEnds;}
   void clear(uint32_t){if(inCell)clearInCell=true;}
   std::array<float,4> clipBounds()const{return clipState;}
   void clip(float x0,float y0,float x1,float y1){clipState={x0,y0,x1,y1};if(inCell)clipInCell=true;else ++liveOps;}
   void clip(std::array<float,4> b){clipState=b;}
   void band(const float*,const float*,int,float,float,uint32_t){++liveOps;}
   void disc(float,float,float,uint32_t){}
   void arc(float,float,float,float,float,float,uint32_t){}
   void rect(float,float,float,float,uint32_t){}
   void rrect(float,float,float,float,float,uint32_t,float=0){}
   void line(float,float,float,float,float,uint32_t){}
   void vline(float,float,float,float,uint32_t){}
   void frame(float,float,float,float,float,uint32_t){}
   void text(float,float,float,const char*,uint32_t){}
   void circle(float,float,float,uint32_t){}
   void ring(float,float,float,float,uint32_t){}
   void style(float,bool){}
   int curve(const float*,int,float,float){++liveOps;return 0;}
   void fill(float,uint32_t){}
   void fillGradient(float,float,float,uint32_t,uint32_t){}
   void stroke(float,uint32_t){}
  };
  frame->display.eqValid=true;
  frame->display.eqHighHz=20000;
  frame->display.lowHz=20;
  frame->display.highHz=20000;
  for(auto page:{LivePage::EQ,LivePage::Dynamic}){
   CellScene cs;
   if(!emitLivePage(cs,page,*frame,800,480,60000))return 27;
   if(cs.cellBegins!=1||cs.cellEnds!=1||cs.inCell||cs.clipInCell||cs.clearInCell||cs.cellAfterLive||cs.liveOps==0)return 28;
  }
 }
 {
  // The gain column of the Dynamic page follows the shown view: the band, or the frequency Spectral Dynamics changes most.
  DisplayTelemetry d;d.dynamicValid=true;d.dynamicGainDb=-3;
  if(!d.gainColumn(-6).active||d.gainColumn(-6).db!=-3||d.gainColumn(6).sign!=1)return 98;
  d.view.spectral=true;
  if(d.gainColumn(-6).active)return 99;
  d.spectralOn=true;d.spectralRangeDb=-12;d.spectral.fftSize=2048;d.spectral.gainDb[4]=-7;d.spectral.gainDb[9]=-2;
  if(!d.gainColumn(6).active||d.gainColumn(6).sign!=-1||d.gainColumn(6).db!=-7)return 100;
 }
 {
  // Mid and Side read levels, not shares of the energy.
  DisplayTelemetry d;d.rms={0,0,.1f,.1f};d.sideFraction=0;
  if(std::abs(live::midSideDb(d).first+20)>.01||live::midSideDb(d).second>-100)return 92;
  d.sideFraction=.5;
  if(std::abs(live::midSideDb(d).first+23.01)>.01||std::abs(live::midSideDb(d).second+23.01)>.01)return 93;
 }
 {
  // Clip lamp and highest peak stay until they are cleared; a short limiter reduction is held, then let go, and its deepest value stays.
  DisplayTelemetry d;synthyboy::plugin::AnalyzerPacket p{};p.postL[5]=1.25f;d.packet(p,44100);
  p.postL[5]=0;for(int i=0;i<700;++i)d.packet(p,44100);   // 2 s
  if(!d.clip[2]||d.clip[3]||d.maximum[2]!=1.25f||d.peaks[2]>.05f||d.held[2]>1.1f)return 94;
  synthyboy::plugin::EQTelemetry t;synthyboy::plugin::PluginConfig c;t.limiter={-6,-2};
  auto next=t;next.limiter={0,-3};t.follow(next);
  if(t.limiter.leftReductionDb!=-6||t.limiter.rightReductionDb!=-3)return 95;
  d.read(t,c,0,.003);t.limiter={};d.read(t,c,0,.4);
  if(std::abs(d.limiterDb+6)>1e-9)return 96;
  d.read(t,c,0,.6);
  if(d.limiterDb!=0||std::abs(d.limiterMaxDb+6)>1e-9)return 97;
  d.clearMaxima();
  if(d.clip[2]||d.maximum[2]!=0||d.limiterMaxDb!=0)return 98;
  using live::onMeters;
  if(!onMeters(LivePage::EQ,1256,1200)||onMeters(LivePage::EQ,1256,1100)||!onMeters(LivePage::Output,1256,100)||onMeters(LivePage::Output,1256,600)||onMeters(LivePage::Stereo,1256,1200))return 99;
 }
 if(std::signbit(shownDb(-.04))||shownDb(-.04)!=0||shownDb(-.06)!=-.06)return 91;   // no "-0.0 dB"
 {
  synthyboy::mpc::AnalyzerScene scenePeak;
  if(!scenePeak.configure(48000))return 100;
  Source tone;tone.limit=32;
  scenePeak.drain(tone,32);
  const auto peak=scenePeak.findPeakNear(980.,0.35,-80.);
  if(!peak||std::abs(peak->frequencyHz-1000.)>30.)return 101;
 }
 return EXIT_SUCCESS;
}

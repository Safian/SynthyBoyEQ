#include <SDKAdapter/AnalyzerModes.h>
#include <SDKAdapter/LivePageViews.h>
#include <cstdlib>
#include <cmath>
#include <array>
struct Source {
 unsigned packets=0,limit=32;
 double frequency=1000;
 bool pollAnalyzer(synthyboy::plugin::AnalyzerPacket& p){
  if(packets==limit)return false;
  p.firstSample=packets++*p.frames;
  for(std::size_t i=0;i<p.frames;++i){
   const auto x=std::sin(2*3.141592653589793*frequency*(p.firstSample+i)/48000.);
   p.preL[i]=static_cast<float>(x*.5);p.postL[i]=static_cast<float>(x*.25);
  }
  return true;
 }
};
struct Scene {
 bool overflow=false;unsigned strokes=0;std::array<float,4> bounds{};
 unsigned lines=0,rects=0;
 float oldest=0,newest=0;
 std::array<float,4> firstCell{},lastCell{};
 std::uint32_t firstColour=0;
 void line(float,float y,float,float,float,std::uint32_t){if(!lines++)oldest=y;newest=y;}
 void rect(float a,float b,float c,float d,std::uint32_t colour){
  lastCell={a,b,c,d};
  if(!rects++){firstCell=lastCell;firstColour=colour;}
 }
 const auto& clipBounds()const{return bounds;}
 void clip(float a,float b,float c,float d){bounds={a,b,c,d};}
 void clip(const std::array<float,4>& b){bounds=b;}
 int curve(const float* p,int n,int,int){for(int i=0;i<n;++i)if(!std::isfinite(p[i]))return -1;return 0;}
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
 // At quarter speed each row covers four 512-sample hops. A wrapped ring
 // with five samples draws ages four and zero, from back to front.
 frame->mode=AnalyzerMode::Waterfall;
 frame->historyCount=5;frame->historyWrite=1;
 frame->settings.decay=60;frame->settings.angle=.4;
 frame->history[28].fill(-12);frame->history[0].fill(6);
 if(!emitAnalyzerMode(scene,*frame,{0,0,321,321},256)||scene.lines!=126)return 22;
 const double expected=320*(.55*(18+60*4*4*512/48000.)/60+.4*4/32);
 if(std::abs(scene.oldest-expected)>.001||scene.newest!=0)return 23;
 // Two time rows per cell, four frequency bins. Keep peaks from the
 // older row and clip the oldest partial cell to its single time interval.
 frame->mode=AnalyzerMode::Spectrogram;
 frame->historyCount=3;frame->settings.palette=2;
 for(auto& row:frame->history)row.fill(-100);
 frame->history[31][3]=6;
 if(!emitAnalyzerMode(scene,*frame,{0,0,321,321},256)||scene.rects!=32)return 24;
 if(scene.firstCell!=std::array<float,4>{300,300,320,320}||scene.firstColour!=0xffffffffu)return 25;
 if(scene.lastCell!=std::array<float,4>{290,0,300,20})return 26;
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
 return EXIT_SUCCESS;
}

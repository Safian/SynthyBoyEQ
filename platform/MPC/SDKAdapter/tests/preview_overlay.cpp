// usage: preview_MpcOverlay OUTDIR
// Offline render harness: synthetic AnalyzerFrame data -> AnalyzerView::describe for every page -> the CPU renderer (renderScene) -> one PNG per page in OUTDIR
// (<page name>.png, the size of the page's graph region). Also asserts that every page draws real content and that AnalyzerPages passes mpckit::validatePages.
#include <SDKAdapter/MpcKitAnalyzer.h>
#include <cstdio>
#include <fstream>
#include <string>

namespace {
using namespace synthyboy;
using namespace synthyboy::mpc;

uint32_t crc32(const unsigned char* p,size_t n,uint32_t c=0xffffffffu){
 for(size_t i=0;i<n;++i){c^=p[i];for(int k=0;k<8;++k)c=(c>>1)^(0xedb88320u&-(c&1));}
 return c;
}
void chunk(std::ofstream& out,const char* type,const std::vector<unsigned char>& data){
 auto be=[&](uint32_t v){const unsigned char b[4]={(unsigned char)(v>>24),(unsigned char)(v>>16),(unsigned char)(v>>8),(unsigned char)v};out.write(reinterpret_cast<const char*>(b),4);};
 be(uint32_t(data.size()));
 std::vector<unsigned char> body(type,type+4);body.insert(body.end(),data.begin(),data.end());
 out.write(reinterpret_cast<const char*>(body.data()),std::streamsize(body.size()));
 be(~crc32(body.data(),body.size()));
}
// Premultiplied ARGB8888 canvas -> RGB PNG (stored deflate blocks, no external dependency).
bool writePng(const std::string& path,const std::vector<uint32_t>& px,int w,int h){
 std::vector<unsigned char> raw;raw.reserve(size_t(h)*(size_t(w)*3+1));
 for(int y=0;y<h;++y){raw.push_back(0);for(int x=0;x<w;++x){const auto v=px[size_t(y)*w+x];raw.push_back((v>>16)&255);raw.push_back((v>>8)&255);raw.push_back(v&255);}}
 std::vector<unsigned char> z{0x78,0x01};
 uint32_t a=1,b=0;for(auto c:raw){a=(a+c)%65521;b=(b+a)%65521;}
 for(size_t pos=0;pos<raw.size();){
  const size_t n=std::min<size_t>(65535,raw.size()-pos);
  z.push_back(pos+n==raw.size()?1:0);z.push_back(n&255);z.push_back(n>>8);z.push_back(~n&255);z.push_back((~n>>8)&255);
  z.insert(z.end(),raw.begin()+long(pos),raw.begin()+long(pos+n));pos+=n;
 }
 const uint32_t ad=(b<<16)|a;for(int s=24;s>=0;s-=8)z.push_back((ad>>s)&255);
 std::ofstream out(path,std::ios::binary);if(!out)return false;
 const unsigned char sig[8]={0x89,'P','N','G','\r','\n',0x1a,'\n'};out.write(reinterpret_cast<const char*>(sig),8);
 auto u32=[](std::vector<unsigned char>& v,uint32_t x){for(int s=24;s>=0;s-=8)v.push_back((x>>s)&255);};
 std::vector<unsigned char> ihdr;u32(ihdr,uint32_t(w));u32(ihdr,uint32_t(h));ihdr.insert(ihdr.end(),{8,2,0,0,0});
 chunk(out,"IHDR",ihdr);chunk(out,"IDAT",z);chunk(out,"IEND",{});
 return bool(out);
}

// Synthetic engine state: the bands of the design picture (1, 4, 8, 12, 15, 18), band 8 dynamic.
struct Fixture {
 plugin::PluginConfig cfg;
 plugin::EQTelemetry telemetry{};
 Fixture(){
  struct B{std::size_t slot;dsp::FilterType type;double hz,gain,q;};
  const B bands[]={{0,dsp::FilterType::LowCut,30,0,.7},{3,dsp::FilterType::Bell,100,4.5,1.2},{7,dsp::FilterType::Bell,480,-3,1.5},{11,dsp::FilterType::Bell,2500,2.2,1.1},
                   {14,dsp::FilterType::Notch,6500,0,4},{17,dsp::FilterType::HighShelf,9000,4,.7}};
  unsigned id=1;
  for(const auto& s:bands){auto& b=cfg.bands[s.slot].emplace();b.type=s.type;b.frequency=s.hz;b.gain=s.gain;b.q=s.q;b.id=id++;}
  auto& d=cfg.dynamics[7].emplace();d.frequency=480;d.q=1.5;d.rangeDb=-6;d.enabled=true;d.thresholdDb=-24;
  telemetry.dynamic[7].appliedGainDb=-3.4;telemetry.dynamic[7].detectorDb=-21;telemetry.dynamic[7].effectiveThresholdDb=-24;
  telemetry.limiter.leftReductionDb=telemetry.limiter.rightReductionDb=-2.5;
 }
 AnalyzerFrame frame(std::size_t slot,AnalyzerMode mode,GraphView view={})const{
  AnalyzerFrame f{};f.valid=true;f.fs=48000;f.sequence=7;f.mode=mode;f.bins=1025;f.settings.source=0;
  unsigned seed=12345;auto noise=[&]{seed=seed*1664525u+1013904223u;return double(seed>>8)/double(1<<24)-.5;};
  for(std::size_t k=0;k<f.bins;++k){
   const double hz=std::max(20.,k*f.fs/2048);
   const double base=-38-9*std::log2(hz/100)*.5+(hz<60?-16*(1-hz/60):0)+std::exp(-std::pow(std::log(hz/100)/.5,2))*9;
   f.pre[k]=base+noise()*9;
  }
  if(!f.display.sampleEQ(cfg,f.fs,&telemetry,&view))std::abort();
  for(std::size_t k=0;k<f.bins;++k){
   const double hz=std::max(20.,k*f.fs/2048),pos=std::clamp(std::log(hz/20)/std::log(f.display.eqHighHz/20),0.,1.)*(DisplayTelemetry::curvePoints-1);
   f.post[k]=f.pre[k]+f.display.eqLeft[std::size_t(pos)];
   f.prePeak[k]=f.pre[k]+5;f.postPeak[k]=f.post[k]+5;
   f.midDb[k]=f.post[k]-1;f.sideDb[k]=f.post[k]-9+noise()*4;
  }
  f.settings.range=72;
  f.rtaCount=31;for(unsigned i=0;i<f.rtaCount;++i)f.rta[i]=float(-18-1.1*i+noise()*8);
  f.scopeCount=f.scopePoints;f.scopePeak=.35f;
  for(unsigned i=0;i<f.scopePoints;++i){const double t=i*.0371;f.scope[i]=dsp::goniometerPoint(float(.3*std::sin(t*7)+.1*std::sin(t*31)+.12*noise()),float(.24*std::sin(t*7+.4)+.1*std::sin(t*31)+.12*noise()));}
  f.waveCount=f.waveColumns;
  for(unsigned i=0;i<f.waveColumns;++i){const float e=float(.75*std::exp(-double(i%86)/30.)+.06),n=float(.1*noise());f.wave[i]={-e+n,e+n,-.8f*e-n,.8f*e-n};}
  for(unsigned i=0;i<f.widthPoints;++i)f.width[i]=float(35+20*std::sin(i*.09)+noise()*12);
  f.historyCount=f.historyRows;for(unsigned age=0;age<f.historyRows;++age)for(unsigned i=0;i<f.historyBands;++i)f.history[age][i]=float(-20-i*.6-(age%43)*.6+noise()*8);
  for(unsigned k=0;k<f.waterfallCount();++k)for(unsigned i=0;i<f.historyBands;++i)f.waterfall[k][i]=float(f.history[k*f.waterfallStep][i]-f.settings.decay*f.settings.historyRowSeconds(f.fs)*k*f.waterfallStep);
  f.display.read(telemetry,cfg,slot);
  f.display.peaks={.62f,.64f,.58f,.6f};f.display.rms={.3f,.31f,.27f,.28f};f.display.held={.72f,.75f,.9f,.94f};f.display.maximum={.8f,.82f,1.02f,1.05f};f.display.clip={false,false,false,true};f.display.limiterMaxDb=-4.2;
  f.display.correlation=.86;f.display.sideFraction=.28;f.display.stereoValid=f.display.meterValid=true;
  return f;
 }
};

struct Counts{unsigned curves=0,rects=0,texts=0,bands=0,discs=0,lines=0;};
Counts count(const gpu::SceneData& d){
 Counts c;
 for(unsigned i=0;i<d.numOps;++i)switch(d.ops[i].op){
  case gpu::kOpCurve:++c.curves;break;case gpu::kOpRect:case gpu::kOpRRect:++c.rects;break;case gpu::kOpText:++c.texts;break;
  case gpu::kOpBand:++c.bands;break;case gpu::kOpDisc:++c.discs;break;case gpu::kOpLine:case gpu::kOpVLine:++c.lines;break;default:break;
 }
 return c;
}
}

int main(int argc,char** argv){
 if(argc!=2){std::fprintf(stderr,"usage: %s OUTDIR\n",argv[0]);return 2;}
 const std::string dir=argv[1];
 AnalyzerPages pages;std::string why;
 if(!mpckit::validatePages(pages,why)){std::fprintf(stderr,"validatePages failed: %s\n",why.c_str());return 1;}
 Fixture fx;AnalyzerFactory factory;AnalyzerOverlayInstance instance;
 auto covered=fx;covered.cfg.bands[0]->cutSlope=18;{auto& b=covered.cfg.bands[19].emplace();b.type=dsp::FilterType::LowCut;b.frequency=100;b.cutSlope=48;b.id=20;}
 struct Spec{int page;std::size_t slot;AnalyzerMode mode;const char* suffix;unsigned minTexts,minRects,minCurves;int variant=0;};   // variant: see viewFor / tweak
 const Spec specs[]={
  {0,3,AnalyzerMode::Spectrum,"",25,60,10},{1,7,AnalyzerMode::Spectrum,"",25,60,10},
  {2,0,AnalyzerMode::Spectrum,"-spectrum",15,10,2},{2,0,AnalyzerMode::RTA,"-rta",15,40,0},{2,0,AnalyzerMode::Spectrogram,"-spectrogram",12,100,0},
  {2,0,AnalyzerMode::Waterfall,"-waterfall",15,10,0},{2,0,AnalyzerMode::Goniometer,"-goniometer",5,10,0},{2,0,AnalyzerMode::StereoFrequency,"-stereo-frequency",15,10,2},
  {2,0,AnalyzerMode::Waveform,"-waveform",3,10,0},
  {0,3,AnalyzerMode::Spectrum,"-zoom-keys",14,100,10,1},{0,3,AnalyzerMode::Spectrum,"-multi",25,60,10,2},{5,3,AnalyzerMode::Spectrum,"",25,100,10,3},
  {0,3,AnalyzerMode::Spectrum,"-sketch",25,60,10,8},{0,3,AnalyzerMode::Spectrum,"-menu",25,60,10,9},{0,0,AnalyzerMode::Spectrum,"-covered",25,60,10,10},
  {1,1,AnalyzerMode::Spectrum,"-spectral",25,60,10,4},{1,7,AnalyzerMode::Spectrum,"-boost",25,60,10,7},{2,0,AnalyzerMode::Spectrum,"-compare-reference",15,10,2,5},{2,0,AnalyzerMode::Spectrum,"-compare-difference",15,10,2,6},
  {3,3,AnalyzerMode::Spectrum,"",25,40,1},{4,3,AnalyzerMode::Spectrum,"",25,100,1}};
 int failures=0;
 uint32_t baseHash[2]={0,0};   // pictures of eq-main and eq-dynamic without a variant, the variants must differ from them
 const auto hashOf=[](const std::vector<uint32_t>& px){uint32_t h=2166136261u;for(auto v:px)h=(h^v)*16777619u;return h;};
 const auto viewFor=[](int variant){
  GraphView v;
  if(variant==1){v.rangeDb=6;v.zoom=3;v.pan=.35;v.keys=true;v.piano=true;}
  if(variant==2){v.multi=true;v.selected=(1u<<0)|(1u<<3)|(1u<<7);}
  if(variant==3){v.fullscreen=true;v.keys=true;}
  if(variant==8){v.sketch=true;v.freeBands=17;}
  return v;
 };
 for(const auto& s:specs){
  const auto& def=pages.page(s.page);
  auto view=factory.make(def);
  auto frame=(s.variant==10?covered:fx).frame(s.slot,s.mode,viewFor(s.variant));
  if(s.variant==4){frame.display.spectralOn=true;frame.display.spectralThresholdDb=-30;frame.display.spectralRangeDb=-12;frame.display.spectralTilt=3;}
  if(s.variant==9)frame.display.graphGeneration=instance.graphEdits.generation();
  if(s.variant==7){frame.display.spectralOn=frame.display.spectralAdaptive=true;frame.display.bands[7].rangeDb=12;frame.display.dynamicGainDb=3.4;}
  if(s.variant==5){frame.matchStatus=MatchStatus::CapturingReference;frame.matchReferenceFrames=140;}
  if(s.variant==6)frame.matchStatus=MatchStatus::Ready;
  if(s.variant==4){frame.display.spectralLowHz=200;frame.display.spectralHighHz=8000;frame.display.spectralDelta=true;}
  if(s.variant==5||s.variant==6){
   frame.settings.compare=unsigned(s.variant-4);frame.cmpCount=64;
   for(unsigned i=0;i<64;++i){frame.cmpFreq[i]=float(20*std::pow(1000.,i/63.));frame.cmpSource[i]=float(-40-8*std::log2(frame.cmpFreq[i]/100)*.5);frame.cmpReference[i]=frame.cmpSource[i]+float(5*std::sin(i*.4));}
  }
  ov::ViewInput in;in.live=&frame;in.instance=&instance;in.io=&instance;
  view->update(in);
  const int w=def.region.w,h=def.region.h;
  if(s.variant==9){   // a held band opens its menu
   const EQGraphGeometry geo(w,h,frame.display,false);const auto& b=frame.display.bands[s.slot];ov::UiStack ui;
   const int x=def.region.x+int(geo.markerX(b.frequency)),y=def.region.y+int(geo.markerY(b.markerDb));
   view->onTouch({ov::TouchEvent::Down,x,y,1000000},ui,instance,1000);
   view->onTouch({ov::TouchEvent::Up,x,y,1700000},ui,instance,1700);
   view->update(in);
  }
  auto data=std::make_unique<gpu::SceneData>();gpu::SceneBuilder scene(*data);
  const bool ok=view->describe(scene,s.page,w,h)&&!scene.overflow;
  const auto c=count(*data);
  std::vector<uint32_t> pixels;ov::renderScene(*data,pixels);
  const std::string name=dir+"/"+std::string(def.name)+s.suffix+".png";
  const bool wrote=writePng(name,pixels,w,h);
  const auto hash=hashOf(pixels);
  if(s.page<2&&s.variant==0&&std::string(s.suffix).empty())baseHash[s.page]=hash;
  // a variant must change the picture of its page (keys / zoom / multi-select / fullscreen / spectral overlay)
  const bool changed=s.variant==0||s.variant==3||hash!=baseHash[s.page==1?1:0];
  const bool content=changed&&c.texts>=s.minTexts&&c.rects>=s.minRects&&c.curves>=s.minCurves&&!std::all_of(pixels.begin(),pixels.end(),[&](uint32_t x){return x==pixels.front();});
  std::printf("%-28s %4dx%-3d ops=%4u points=%5u curves=%3u bands=%2u rects=%3u texts=%3u discs=%3u lines=%3u %s\n",(std::string(def.name)+s.suffix).c_str(),w,h,data->numOps,data->numPoints,c.curves,c.bands,c.rects,c.texts,c.discs,c.lines,ok&&wrote&&content?"OK":"FAIL");
  if(!ok||!wrote||!content)++failures;
 }
 std::printf(failures?"PREVIEW_FAILED\n":"PREVIEW_OK\n");
 return failures?1:0;
}

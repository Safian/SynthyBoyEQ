#include <SDKAdapter/PageBinding.h>
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/DisplayTelemetry.h>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){
 using namespace synthyboy;
 using B=mpc::PageBinding;
 plugin::PluginConfig initial;
 initial.bands[2]=dsp::BandConfig{};
 initial.dynamics[2]=dsp::DynamicConfig{};
 plugin::PresetManager manager(48000,initial);
 CHECK(B::read(manager,"OutputProcessing","inputGainDb")==.5);
 CHECK(B::write(manager,"OutputProcessing","inputGainDb",.75));
 CHECK(B::read(manager,"OutputProcessing","inputGainDb")==.75);
 float l[512]{},r[512]{};
 CHECK(manager.process(l,r,512));
 CHECK(B::write(manager,"StereoWidth","width",.25));
 CHECK(B::read(manager,"StereoWidth","width")==.25);
 CHECK(manager.process(l,r,512));
 CHECK(!B::write(manager,"DynamicEQ","rangeDb",.5,1));
 CHECK(!B::write(manager,"OutputProcessing","pan",.5));
 CHECK(!B::write(manager,"StereoWidth","width",2));
 CHECK(B::write(manager,"DynamicEQ","rangeDb",.25,2));
 CHECK(B::read(manager,"DynamicEQ","rangeDb",2)==.25);
 CHECK(manager.process(l,r,512));
 CHECK(manager.undoLive());
 CHECK(manager.process(l,r,512));
 CHECK(B::read(manager,"DynamicEQ","rangeDb",2)==.5);
 CHECK(B::write(manager,"StereoBalance","balance",.75));
 CHECK(manager.state().output.balance==.5);
 CHECK(manager.process(l,r,512));
 CHECK(B::write(manager,"StereoWidth","mono",1));
 CHECK(manager.state().output.width==0);
 CHECK(B::read(manager,"StereoWidth","mono")==1.);
 CHECK(manager.process(l,r,512));
 CHECK(B::write(manager,"StereoWidth","mono",0));
 CHECK(manager.state().output.width==dsp::width_parameters::widthDefault);
 CHECK(manager.process(l,r,512));
 CHECK(B::write(manager,"DynamicsGainComputer","mode",1,2));
 CHECK(manager.state().dynamics[2]->mode==dsp::DynamicsMode::ExpandBelow);
 CHECK(manager.process(l,r,512));
 CHECK(B::write(manager,"SidechainDetector","source",1,2));
 CHECK(B::read(manager,"SidechainDetector","source",2)==1.);
 CHECK(manager.process(l,r,512));
 CHECK(!B::write(manager,"SidechainDetector","source",1,1));
 CHECK(!B::write(manager,"Limiter","enabled",1));
 CHECK(!manager.state().limiter.enabled);
 CHECK(B::writeStopped(manager,"Limiter","enabled",1));
 CHECK(B::read(manager,"Limiter","enabled")==1.);
 CHECK(B::writeStopped(manager,"Limiter","mode",1));
 CHECK(manager.state().limiter.mode==dsp::LimiterMode::TruePeak);
 CHECK(B::writeStopped(manager,"Limiter","ceilingDb",.25));
 CHECK(std::abs(*B::read(manager,"Limiter","ceilingDb")-.25)<1e-12);
 CHECK(B::writeStopped(manager,"ParametricEQ","gainScale",.5));
 CHECK(B::read(manager,"ParametricEQ","gainScale")==.5);
 CHECK(B::writeStopped(manager,"SpectralDynamics","density",.5));
 CHECK(std::abs(*B::read(manager,"SpectralDynamics","density")-.5)<1e-12);
 CHECK(!B::writeStopped(manager,"Limiter","lookaheadMs",2));
 CHECK(!B::requestScheduled(manager,"Limiter","enabled",0));
 auto config=mpc::pageHostDefaults();
 mpc::PageHostValues host{};
 for(std::size_t i=0;i<host.size();++i){
  const auto& f=mpc::pageHostFields[i];
  auto v=B::readConfig(config,f.owner,f.key,mpc::pageSlot(f));
  CHECK(v.has_value());host[i]=static_cast<float>(*v);
 }
 CHECK(mpc::applyPageHost(config,host));
 CHECK(plugin::prepareEngine(48000,config)!=nullptr);
 plugin::PresetManager pageManager(48000,config);
 host[0]=.25f;host[7]=.75f;host[12]=.75f;
 CHECK(mpc::applyPageHost(config,host));
 CHECK(pageManager.commitLive(config));
 CHECK(pageManager.process(l,r,512));
 CHECK(B::read(pageManager,"StereoWidth","width")==.75);
 CHECK(B::read(pageManager,"OutputProcessing","inputGainDb")==.75);
 // Independent dynamic slots, linked frequency/Q, append-only host indices.
 CHECK(mpc::bandHostIndex(0,0)==1&&mpc::bandHostIndex(23,5)==144);
 CHECK(mpc::dynamicHostIndex(0,0)==145);
 CHECK(mpc::dynamicHostIndex(1,0)==192);
 CHECK(mpc::dynamicProxyBase==353);
 mpc::DynamicHostValues dynamicValues{};
 for(auto& row:dynamicValues)for(std::size_t f=0;f<row.size();++f)row[f]=host[f];
 config.bands[2]=dsp::BandConfig{};
 config.bands[2]->frequency=2400;
 dynamicValues[0][6]=0;
 dynamicValues[2][6]=1;
 dynamicValues[2][1]=.25;
 CHECK(mpc::applyDynamicHost(config,dynamicValues));
 CHECK(!config.dynamics[0]->enabled&&config.dynamics[2]->enabled);
 CHECK(config.dynamics[2]->frequency==2400);
 CHECK(B::readConfig(config,"DynamicEQ","rangeDb",2)==.25);
 CHECK(plugin::prepareEngine(48000,config)!=nullptr);
 plugin::EQTelemetry telemetry{};
 telemetry.dynamic[2].appliedGainDb=-6;
 telemetry.dynamic[2].detectorDb=-12;
 mpc::DisplayTelemetry display;
 display.read(telemetry,config,2);
 CHECK(display.dynamicSlot==2&&display.dynamicValid&&display.dynamicGainDb==-6&&display.detectorDb==-12);
 {
  plugin::PluginConfig vacant;
  for(std::size_t s=0;s<vacant.bands.size();++s){vacant.bands[s]=mpc::slotDefaultBand(s);vacant.dynamics[s]=dsp::DynamicConfig{};vacant.dynamics[s]->enabled=false;}
  mpc::DisplayTelemetry empty;
  CHECK(empty.sampleEQ(vacant,48000));
  for(const auto& c:empty.bands)CHECK(!c.present);
  vacant.bands[3]->enabled=true;vacant.bands[3]->q=1.7;
  CHECK(empty.sampleEQ(vacant,48000)&&empty.bands[3].present&&empty.bands[3].q==1.7&&!empty.bands[4].present);
  // The marker of a band that is switched off follows its gain; the curve stays flat.
  vacant.bands[3]->type=dsp::FilterType::Bell;vacant.bands[3]->gain=4.7;vacant.bands[3]->enabled=false;
  CHECK(empty.sampleEQ(vacant,48000)&&!empty.bands[3].enabled&&std::abs(empty.bands[3].markerDb-4.7)<.05&&std::abs(empty.eqLeft[empty.eqLeft.size()/2])<1e-6);
 }
 {   // The graph's readout shows the set values, not the response at the marker, and only what the type uses.
  plugin::PluginConfig c;c.staticGainScale=.5;
  mpc::DisplayTelemetry d;
  using Type=dsp::FilterType;
  const auto text=[&](Type type,double cutSlope=0,bool brickwall=false){
   dsp::BandConfig b;b.type=type;b.frequency=200;b.gain=6;b.q=.71;b.enabled=true;b.tiltSlope=1.5;b.cutSlope=cutSlope;b.brickwall=brickwall;c.bands[4]=b;
   c.advanced.linearPhaseTaps=brickwall?1023:0;
   return d.sampleEQ(c,48000)?mpc::bandReadout(4,d.bands[4]):std::string("refused");
  };
  CHECK(text(Type::Bell)=="B5  200 Hz  +6.0 dB  Q 0.71"&&text(Type::LowShelf)==text(Type::Bell)&&text(Type::TiltShelf)==text(Type::Bell));
  CHECK(text(Type::Notch)=="B5  200 Hz  Q 0.71"&&text(Type::LowCut)==text(Type::Notch));
  CHECK(text(Type::FlatTilt)=="B5  200 Hz  +1.5 dB/oct"&&text(Type::LowCut,18)=="B5  200 Hz  18 dB/oct  Q 0.71"&&text(Type::LowCut,6)=="B5  200 Hz  6 dB/oct"&&text(Type::HighCut,18,true)=="B5  200 Hz  Brickwall");
 }
 CHECK(display.sampleEQ(config,48000));
 const auto staticCurve=display.eqLeft;
 CHECK(display.sampleEQ(config,48000,&telemetry));
 CHECK(display.eqLeft!=staticCurve);
 CHECK(display.bands[2].dynamic&&display.bands[2].frequency==2400);
 CHECK(display.bands[2].gainDb==-6&&display.bands[2].rangeDb==config.dynamics[2]->rangeDb);
 CHECK(display.bands[2].base!=display.bands[2].live);
 CHECK(display.bands[2].base!=display.bands[2].range);
 // The band-specific curve is the actual affected-component response;
 // the overall response still uses the ordered stereo routing matrix.
 auto routed=config;
 routed.bands[0]->gain=6;routed.bands[0]->placement=dsp::Placement::Mid;
 routed.bands[2]->placement=dsp::Placement::Side;routed.dynamics[2]->placement=dsp::Placement::Side;
 CHECK(display.sampleEQ(routed,48000,&telemetry));
 auto bank=std::make_unique<dsp::ParametricEQ>();
 CHECK(bank->prepare(48000));
 for(std::size_t slot=0;slot<routed.bands.size();++slot)
  if(routed.bands[slot])CHECK(bank->configure(slot,*routed.bands[slot]));
 for(std::size_t i:{0u,127u,255u,511u}){
  const auto hz=display.curveHz[i];
  auto h=bank->response(hz);
  auto correction=dsp::DynamicEQ::frozenResponse(48000,*routed.dynamics[2],hz,-6);
  CHECK(correction);
  h=dsp::ParametricEQ::cascadeResponse(h,*correction,dsp::Placement::Side);
  CHECK(std::abs(display.eqLeft[i]-20*std::log10(std::max(1e-15,std::abs(h.ll))))<1e-8);
  CHECK(std::abs(display.eqRight[i]-20*std::log10(std::max(1e-15,std::abs(h.rr))))<1e-8);
 }
 // Curves that follow the moving gains are those of a full sampling, also with Side and Left bands and with a gain that stands still.
 {
  auto moving=routed;
  for(const std::size_t s:{5u,6u}){
   dsp::BandConfig b;b.type=s==5?dsp::FilterType::LowShelf:dsp::FilterType::Bell;b.frequency=s==5?150:6000;b.gain=4;b.placement=s==5?dsp::Placement::Stereo:dsp::Placement::Left;moving.bands[s]=b;
   dsp::DynamicConfig d;d.enabled=true;d.type=b.type;d.frequency=b.frequency;d.q=b.q;d.placement=b.placement;d.rangeDb=-9;moving.dynamics[s]=d;
  }
  const auto cache=std::make_unique<mpc::CurveCache>();
  mpc::DisplayTelemetry followed,full;auto now=telemetry;
  CHECK(!cache->current(nullptr)&&!followed.followDynamics(now,*cache));
  CHECK(followed.sampleEQ(moving,48000,&now,nullptr,nullptr,cache.get())&&cache->current(nullptr));
  for(const double gain:{-3.,-3.,-8.5,0.}){
   now.dynamic[5].appliedGainDb=gain;now.dynamic[6].appliedGainDb=gain/2;
   CHECK(followed.followDynamics(now,*cache)&&full.sampleEQ(moving,48000,&now));
   for(std::size_t i=0;i<full.curvePoints;++i){
    CHECK(std::abs(followed.eqLeft[i]-full.eqLeft[i])<1e-9&&std::abs(followed.eqRight[i]-full.eqRight[i])<1e-9);
    for(const std::size_t s:{2u,5u,6u})CHECK(followed.bands[s].live[i]==full.bands[s].live[i]&&followed.bands[s].range[i]==full.bands[s].range[i]);
   }
   CHECK(followed.bands[5].gainDb==gain&&followed.bands[2].gainDb==-6);
  }
  now.dynamic[5].appliedGainDb=std::nan("");
  CHECK(!followed.followDynamics(now,*cache)&&!followed.eqValid&&!cache->current(nullptr));
 }
 // Every band has its own frequency among the points: narrow peaks keep their height, also two that are closer than one step.
 {
  plugin::PluginConfig narrow;
  const double at[]={20.5,997.3,1003.1,1003.2,7777.7,19990};
  for(std::size_t s=0;s<std::size(at);++s){dsp::BandConfig b;b.frequency=at[s];b.q=20;b.gain=s%2?-30:30;narrow.bands[s]=b;}
  mpc::DisplayTelemetry d;mpc::GraphView zoomed;zoomed.zoom=4;zoomed.pan=.5;
  for(const mpc::GraphView* view:std::initializer_list<const mpc::GraphView*>{nullptr,&zoomed}){
   CHECK(d.sampleEQ(narrow,48000,nullptr,view));
   for(std::size_t i=1;i<d.curvePoints;++i)CHECK(d.curveHz[i]>d.curveHz[i-1]);
   CHECK(std::abs(d.curveHz.front()-d.lowHz)<1e-9&&d.curveHz.back()==d.highHz);
   for(std::size_t s=0;s<std::size(at);++s)if(at[s]>d.lowHz&&at[s]<d.highHz){
    const auto i=std::size_t(std::find(d.curveHz.begin(),d.curveHz.end(),at[s])-d.curveHz.begin());
    CHECK(i<d.curvePoints&&std::abs(double(d.bands[s].base[i])-(s%2?-30:30))<.1);
   }
  }
 }
 CHECK(display.sampleEQ(config,48000,&telemetry));
 const auto response=dsp::DynamicEQ::frozenResponse(48000,*config.dynamics[2],2400,-6);
 CHECK(response&&std::abs(20*std::log10(std::abs(*response))+6)<1e-8);
 display.read(telemetry,config,0);
 CHECK(!display.dynamicValid&&display.dynamicGainDb==0);
 // Actual STFT frame, through the managed telemetry queue into the display.
 // A right-only 1.5 kHz tone drives exactly one enabled FFT bin to its limit.
 for(bool linked:{false,true}){
  plugin::PluginConfig spec;
  spec.advanced.spectralFFT=512;
  auto& shape=spec.advanced.spectral;
  shape.lowHz=1499;shape.highHz=1501;shape.stereoLink=linked;
  shape.thresholdDb=-60;shape.ratio=4;shape.rangeDb=linked?6:-9;
  shape.attackMs=shape.releaseMs=0;
  auto spectralManager=std::make_unique<plugin::PresetManager>(48000,spec,512);
  for(unsigned i=0;i<512;++i){l[i]=0;r[i]=float(.5*std::sin(2*dsp::pi*1500*i/48000));}
  CHECK(spectralManager->process(l,r,64)&&spectralManager->pollTelemetry(telemetry));
  CHECK(!telemetry.spectral.fftSize);
  CHECK(spectralManager->process(l+64,r+64,448)&&spectralManager->pollTelemetry(telemetry));
  display.read(telemetry,spec);
  const auto& snapshot=display.spectral;
  CHECK(snapshot.fftSize==512);
  unsigned active=0;
  for(std::size_t i=0;i<snapshot.columns;++i)if(snapshot.gainDb[i]!=0){
   CHECK(snapshot.edgeHz(i+1)>1499*std::pow(2.,-1./3)&&snapshot.edgeHz(i)<=1501*std::pow(2.,1./3));
   CHECK(std::abs(snapshot.gainDb[i])<=std::abs(shape.rangeDb)+1e-5);
   if(snapshot.edgeHz(i)<=1500&&snapshot.edgeHz(i+1)>1500){++active;CHECK(std::abs(snapshot.gainDb[i]-shape.rangeDb)<1e-5);}
  }
  CHECK(active==1);
  spec.advanced.spectralFFT=1024;
  display.read(telemetry,spec);
  CHECK(!display.spectral.fftSize);
 }
 // A limiter topology change is warmed and crossfaded at a stable PDC budget.
 CHECK(mpc::limiterHostBase==360);
 dsp::LimiterConfig longest;longest.enabled=true;longest.mode=dsp::LimiterMode::TruePeak;longest.lookaheadMs=20;
 const auto budget=*dsp::LookaheadLimiter::latencyFor(48000,longest);
 CHECK(budget>=960);
 plugin::PluginConfig clean;
 plugin::PresetManager padded(48000,clean,budget);
 std::vector<float> pl(budget+512),pr(pl.size());
 pl[0]=pr[0]=.1f;
 CHECK(padded.process(pl.data(),pr.data(),pl.size()));
 CHECK(std::abs(pl[budget]-.1f)<1e-6&&padded.latency()==budget);
 for(std::size_t n=0;n<budget;++n)CHECK(pl[n]==0);
 auto limited=clean;limited.limiter.enabled=true;limited.limiter.mode=dsp::LimiterMode::TruePeak;limited.limiter.lookaheadMs=20;
 CHECK(padded.commitLivePadded(limited));
 CHECK(padded.resetPaddedAudioQuiescent()&&padded.replayPaddedState());
 std::fill(pl.begin(),pl.end(),0);std::fill(pr.begin(),pr.end(),0);
 pl[0]=pr[0]=.1f;
 CHECK(padded.process(pl.data(),pr.data(),pl.size()));
 for(std::size_t n=0;n<budget;++n)CHECK(pl[n]==0);
 CHECK(std::abs(pl[budget])>.05f&&padded.latency()==budget);
 CHECK(padded.commitLivePadded(clean));
 std::fill(pl.begin(),pl.end(),0);std::fill(pr.begin(),pr.end(),0);
 for(int i=0;i<4;++i)CHECK(padded.process(pl.data(),pr.data(),pl.size()));
 CHECK(padded.latency()==budget);
 return EXIT_SUCCESS;
}


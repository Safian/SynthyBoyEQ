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
  const auto hz=20*std::pow(display.eqHighHz/20,i/double(display.curvePoints-1));
  auto h=bank->response(hz);
  auto correction=dsp::DynamicEQ::frozenResponse(48000,*routed.dynamics[2],hz,-6);
  CHECK(correction);
  h=dsp::ParametricEQ::cascadeResponse(h,*correction,dsp::Placement::Side);
  CHECK(std::abs(display.eqLeft[i]-20*std::log10(std::max(1e-15,std::abs(h.ll))))<1e-8);
  CHECK(std::abs(display.eqRight[i]-20*std::log10(std::max(1e-15,std::abs(h.rr))))<1e-8);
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
  CHECK(spectralManager->process(l,r,128)&&spectralManager->pollTelemetry(telemetry));
  CHECK(!telemetry.spectral.fftSize);
  CHECK(spectralManager->process(l+128,r+128,384)&&spectralManager->pollTelemetry(telemetry));
  display.read(telemetry,spec);
  const auto& snapshot=display.spectral;
  CHECK(snapshot.fftSize==512);
  unsigned active=0;
  for(std::size_t i=0;i<snapshot.columns;++i)if(snapshot.gainDb[i]!=0){
   ++active;
   CHECK(snapshot.edgeHz(i)<=1500&&snapshot.edgeHz(i+1)>1500);
   CHECK(std::abs(snapshot.gainDb[i]-shape.rangeDb)<1e-5);
  }
  CHECK(active==1);
  spec.advanced.spectralFFT=1024;
  display.read(telemetry,spec);
  CHECK(!display.spectral.fftSize);
 }
 // A limiter topology change is warmed and crossfaded at a stable PDC budget.
 CHECK(mpc::limiterHostBase==360);
 const auto budget=mpc::limiterLatencyBudget(48000);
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


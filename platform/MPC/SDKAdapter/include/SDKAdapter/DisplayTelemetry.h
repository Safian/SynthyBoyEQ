#pragma once
#include <PresetManager/PresetManager.h>
#include <SDKAdapter/SlotDefaults.h>
#include <array>
#include <cstdint>
namespace synthyboy::mpc {
// Graph-view state of the toolbar, published by the control worker in every frame (the overlay reads no host parameters).
struct GraphView {
 double rangeDb=12,zoom=1,pan=.5;
 bool piano=false,sketch=false,fullscreen=false,multi=false,spectrum=true,keys=true;
 std::uint32_t selected=0;   // multi-selected slots, one bit each (BandSelection)
 std::uint16_t scaleMask=0;int scaleRoot=0;   // note scale of the guides and the piano snap (NoteScale.h): pitch-class mask (0 = Off) and its root
 // Visible log-frequency window over [20 Hz, fullHigh]: zoom 1 shows all, pan 0 / 1 the lowest / highest window.
 void window(double fullHigh,double& low,double& high)const noexcept {
  const double a=std::log(20.),b=std::log(std::max(21.,fullHigh)),span=(b-a)/std::max(1.,zoom),start=a+std::clamp(pan,0.,1.)*((b-a)-span);
  low=std::exp(start);high=std::exp(start+span);
 }
 bool operator==(const GraphView& o)const noexcept {
  return rangeDb==o.rangeDb&&zoom==o.zoom&&pan==o.pan&&piano==o.piano&&sketch==o.sketch&&fullscreen==o.fullscreen&&multi==o.multi&&spectrum==o.spectrum&&keys==o.keys&&selected==o.selected&&scaleMask==o.scaleMask&&scaleRoot==o.scaleRoot;
 }
};
struct DisplayTelemetry {
 static constexpr std::size_t curvePoints=512;
 struct BandCurve {
  std::array<float,curvePoints> base{},live{},range{};
  double frequency=0,markerDb=0,gainDb=0,rangeDb=0;
  double q=1.0;
  bool present=false,enabled=false,dynamic=false,staticQ=true;
  bool hasQ(bool dynamicPage)const noexcept {return staticQ||(dynamicPage&&dynamic);}
  std::uint32_t id=0; // persistent band id (BandConfig::id), 0 = none yet
 };
 std::array<double,curvePoints> eqLeft{},eqRight{};
 std::array<BandCurve,dsp::ParametricEQ::capacity> bands{};
 double eqHighHz=20000,lowHz=20,highHz=20000;   // eqHighHz: the top of the full range; [lowHz, highHz]: the window the curves were sampled over
 GraphView view;
 bool spectralOn=false;double spectralThresholdDb=0,spectralRangeDb=0;
 plugin::SpectralGainSnapshot spectral{};
 std::array<float,4> peaks{},rms{};
 std::array<bool,4> clip{};
 double correlation=0,sideFraction=0,detectorDb=-300,dynamicGainDb=0,thresholdDb=0,limiterDb=0;
 std::uint64_t revision=0;
 unsigned graphGeneration=0;
 std::size_t dynamicSlot=0;
 bool eqValid=false,meterValid=false,stereoValid=false,dynamicValid=false;
 bool sampleEQ(const plugin::PluginConfig& config,double fs,const plugin::EQTelemetry* telemetry=nullptr,const GraphView* graphView=nullptr) {
  // Prepare coefficient-only plans once per snapshot. No DSP runtime state is read.
  using EQ=dsp::ParametricEQ;
  eqValid=false;
  if(!std::isfinite(fs)||fs<=40)return false;
  eqHighHz=std::min(20000.,fs*.49);
  if(eqHighHz<=20)return false;
  if(graphView)view=*graphView;
  view.window(eqHighHz,lowHz,highHz);
  spectralOn=config.advanced.spectralFFT!=0;spectralThresholdDb=config.advanced.spectral.thresholdDb;spectralRangeDb=config.advanced.spectral.rangeDb;
  EQ::PreparedBank plans{};
  std::array<std::optional<dsp::BiquadCoefficients>,EQ::capacity> correction{};
  std::array<double,EQ::capacity> liveDelta{},rangeDelta{};
  for(std::size_t slot=0;slot<bands.size();++slot){
   auto& curve=bands[slot];curve={};
   const auto& b=config.bands[slot];const auto& d=config.dynamics[slot];
   const auto def=slotDefaultBand(slot);
   const bool factoryVacant=(!d||!d->enabled)&&b&&!b->enabled&&
    b->type==def.type&&b->placement==def.placement&&
    std::abs(b->frequency-def.frequency)<=1e-2&&
    std::abs(b->gain-def.gain)<=1e-4&&
    std::abs(b->q-def.q)<=1e-4&&
    b->cutSlope==def.cutSlope&&
    b->tiltSlope==def.tiltSlope&&
    b->brickwall==def.brickwall;
   curve.present=(bool(b)&&!factoryVacant)||(d&&d->enabled);curve.enabled=b&&b->enabled;curve.dynamic=d&&d->enabled;curve.id=b?b->id:0;
   if(!curve.present)continue;
   using Type=dsp::FilterType;
   const bool cut=b&&(b->type==Type::LowCut||b->type==Type::HighCut);
   curve.staticQ=b&&b->type!=Type::FlatTilt&&(!cut||(!b->brickwall&&b->cutSlope==0));
   if(b&&!EQ::prepareBand(fs,*b,plans[slot],config.staticGainScale,config.advanced.linearPhaseTaps!=0))return false;
   curve.frequency=b?b->frequency:d->frequency;curve.q=b?b->q:1.0;
   curve.markerDb=20*std::log10(std::max(1e-15,std::abs(EQ::preparedResponse(plans[slot],curve.frequency))));
   if(curve.dynamic){
    correction[slot]=dsp::DynamicEQ::correctionCoefficients(fs,*d);if(!correction[slot])return false;
    curve.gainDb=telemetry?telemetry->dynamic[slot].appliedGainDb:0;
    curve.rangeDb=d->rangeDb;
    if(!std::isfinite(curve.gainDb)||!std::isfinite(curve.rangeDb))return false;
    liveDelta[slot]=std::pow(10.,curve.gainDb/20)-1.;
    rangeDelta[slot]=std::pow(10.,curve.rangeDb/20)-1.;
   }
  }
  const auto db=[](std::complex<double> h){return 20*std::log10(std::max(1e-15,std::abs(h)));};
  for(std::size_t i=0;i<curvePoints;++i){
   const auto hz=lowHz*std::pow(highHz/lowHz,i/double(curvePoints-1));
   EQ::Response combined;
   for(std::size_t slot=0;slot<bands.size();++slot){
    auto& curve=bands[slot];
    if(!curve.enabled&&!curve.dynamic)continue;
    const auto h=EQ::preparedResponse(plans[slot],hz);
    curve.base[i]=curve.live[i]=curve.range[i]=float(db(h));
    if(curve.enabled)combined=EQ::cascadeResponse(combined,h,config.bands[slot]->placement);
   }
   for(std::size_t slot=0;slot<bands.size();++slot)if(correction[slot]){
    auto& curve=bands[slot];
    const auto c=correction[slot]->response(2*dsp::pi*hz/fs);
    const auto live=1.+liveDelta[slot]*c;
    // Band curves show the scalar response of the affected component, while
    // the total preserves the actual ordered L/R routing matrix.
    const auto h=EQ::preparedResponse(plans[slot],hz);
    curve.live[i]=float(db(h*live));
    curve.range[i]=float(db(h*(1.+rangeDelta[slot]*c)));
    combined=EQ::cascadeResponse(combined,live,config.dynamics[slot]->placement);
   }
   eqLeft[i]=db(combined.ll);eqRight[i]=db(combined.rr);
  }
  eqValid=true;++revision;return true;
 }
 void read(const plugin::EQTelemetry& t,const plugin::PluginConfig& config,std::size_t slot=0) noexcept {
  spectral=t.spectral.fftSize==config.advanced.spectralFFT?t.spectral:plugin::SpectralGainSnapshot{};
  dynamicSlot=std::min(slot,config.dynamics.size()-1);
  const auto& band=t.dynamic[dynamicSlot];
  detectorDb=band.detectorDb;dynamicGainDb=band.appliedGainDb;
  thresholdDb=band.effectiveThresholdDb;dynamicValid=config.dynamics[dynamicSlot]&&config.dynamics[dynamicSlot]->enabled;
  limiterDb=std::min(t.limiter.leftReductionDb,t.limiter.rightReductionDb);++revision;
 }
 void packet(const plugin::AnalyzerPacket& p)noexcept{
  const float* chans[]={p.preL.data(),p.preR.data(),p.postL.data(),p.postR.data()};
  for(unsigned c=0;c<4;++c){double sum=0;float peak=0;for(unsigned i=0;i<p.frames;++i){const float x=chans[c][i];if(!std::isfinite(x))return;sum+=double(x)*x;peak=std::max(peak,std::abs(x));}
   peaks[c]=std::max(peak,peaks[c]*.98f);rms[c]=float(std::sqrt(sum/p.frames));clip[c]=peak>=1;
  }
  double ll=0,rr=0,lr=0;for(unsigned i=0;i<p.frames;++i){double l=p.postL[i],r=p.postR[i];ll+=l*l;rr+=r*r;lr+=l*r;}
  stereoValid=ll+rr>1e-20;
  correlation=ll>1e-20&&rr>1e-20?std::clamp(lr/std::sqrt(ll*rr),-1.,1.):0;
  sideFraction=stereoValid?std::clamp((ll+rr-2*lr)/(2*(ll+rr)),0.,1.):0;
  meterValid=true;++revision;
 }
};
}


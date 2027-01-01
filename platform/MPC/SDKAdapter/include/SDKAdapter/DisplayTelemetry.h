#pragma once
#include <cstdio>
#include <string>
#include <PresetManager/PresetManager.h>
#include <LevelMeter/LevelMeter.h>
#include <PhaseCorrelation/PhaseCorrelation.h>
#include <SDKAdapter/CoveredBands.h>
#include <SDKAdapter/SlotDefaults.h>
#include <array>
#include <complex>
#include <cstdint>
#include <memory>
#include <optional>
namespace synthyboy::mpc {
// Graph-view state of the toolbar, published by the control worker in every frame (the overlay reads no host parameters).
struct GraphView {
 double rangeDb=12,zoom=1,pan=.5;
 bool piano=false,sketch=false,fullscreen=false,multi=false,spectrum=true,keys=true;
 bool spectral=false;        // the Dynamic page shows Spectral Dynamics
 std::uint32_t selected=0;   // multi-selected slots, one bit each (BandSelection)
 unsigned freeBands=0;       // slots a sketch can fill; counted only while Sketch is on
 std::uint16_t scaleMask=0;int scaleRoot=0;   // note scale of the guides and the piano snap (NoteScale.h): pitch-class mask (0 = Off) and its root
 // Visible log-frequency window over [20 Hz, fullHigh]: zoom 1 shows all, pan 0 / 1 the lowest / highest window.
 void window(double fullHigh,double& low,double& high)const noexcept {
  const double a=std::log(20.),b=std::log(std::max(21.,fullHigh)),span=(b-a)/std::max(1.,zoom),start=a+std::clamp(pan,0.,1.)*((b-a)-span);
  low=std::exp(start);high=std::exp(start+span);
 }
 bool operator==(const GraphView& o)const noexcept {
  return rangeDb==o.rangeDb&&zoom==o.zoom&&pan==o.pan&&piano==o.piano&&sketch==o.sketch&&fullscreen==o.fullscreen&&multi==o.multi&&spectrum==o.spectrum&&keys==o.keys&&spectral==o.spectral&&selected==o.selected&&freeBands==o.freeBands&&scaleMask==o.scaleMask&&scaleRoot==o.scaleRoot;
 }
};
// What the curves keep between two pictures. Too large for the frames, therefore not part of DisplayTelemetry.
// The phase stage costs a transform per filter: its response stays until the stage or the points change. While bands only move by their
// dynamics, everything but the moving gains stays (DisplayTelemetry::followDynamics).
class CurveCache {
public:
 static constexpr std::size_t points=512;
 using Points=std::array<double,points>;
 using Response=dsp::ParametricEQ::Response;
 // False when the settings behind the curves were never sampled, or the phase stage is another one since then.
 bool current(const plugin::SignalChain::PhaseBank* bank)const noexcept{return valid_&&phase_==(bank!=nullptr)&&(!bank||bank->serial==serial_);}
private:
 friend struct DisplayTelemetry;
 const std::array<Response,points>& read(const plugin::SignalChain::PhaseBank& bank,const Points& hz){
  if(serial_!=bank.serial||hz_!=hz){bank.response(hz.data(),hz.size(),total_.data());hz_=hz;serial_=bank.serial;}
  return total_;
 }
 struct Moving {std::size_t slot=0;dsp::DynamicConfig config{};double drawnDb=0;std::array<std::complex<double>,points> live{};};
 std::uint64_t serial_=0;Points hz_{};std::array<Response,points> total_{};
 bool valid_=false,phase_=false;double fs_=0;
 std::array<std::complex<double>,points> z1_{};
 std::array<Response,points> fixed_{};   // all but the moving gains
 std::array<Moving,dsp::ParametricEQ::capacity> moving_{};std::size_t count_=0;
 CoveredBands covered_{};
};
struct DisplayTelemetry {
 static constexpr std::size_t curvePoints=CurveCache::points;
 struct BandCurve {
  std::array<float,curvePoints> base{},live{},range{};
  double frequency=0,markerDb=0,gainDb=0,rangeDb=0;
  double q=1.0;
  double gain=0,slope=0;   // the set values: Gain in dB, slope of a fixed cut or a Flat Tilt in dB/oct
  dsp::FilterType type=dsp::FilterType::Bell;
  bool present=false,enabled=false,dynamic=false,staticQ=true,brickwall=false;
  int coveredBy=-1;   // the slot of the cut that leaves this band almost nothing to change (CoveredBands.h), or -1
  bool hasQ(bool dynamicPage)const noexcept {return staticQ||(dynamicPage&&dynamic);}
  std::uint32_t id=0; // persistent band id (BandConfig::id), 0 = none yet
 };
 std::array<double,curvePoints> curveHz{};   // the frequency of every point: even steps on the log axis, and the exact frequency of every band
 std::array<double,curvePoints> eqLeft{},eqRight{};
 std::array<BandCurve,dsp::ParametricEQ::capacity> bands{};
 double eqHighHz=20000,lowHz=20,highHz=20000;   // eqHighHz: the top of the full range; [lowHz, highHz]: the window the curves were sampled over
 GraphView view;
 bool spectralOn=false,spectralAdaptive=false,spectralDelta=false;double spectralThresholdDb=0,spectralRangeDb=0,spectralTilt=0,spectralLowHz=20,spectralHighHz=20000;
 // How far the graph goes up or down: the markers of the bands that are shown, and the top of the curve while no band moves with the sound.
 // The bottom of a cut or a notch has no end and does not count.
 double reachDb()const noexcept{
  if(!eqValid)return 0;
  double reach=0;bool moving=false;
  const auto see=[&](double db){if(std::isfinite(db)&&db>-40)reach=std::max(reach,std::abs(db));};
  for(std::size_t s=0;s<bands.size();++s){
   const auto& b=bands[s];if(!b.present||(!b.enabled&&!b.dynamic&&s!=dynamicSlot))continue;
   see(b.markerDb);if(b.dynamic){moving=true;see(b.markerDb+b.rangeDb);}
  }
  if(!moving)for(std::size_t i=0;i<curvePoints;++i)see(std::max({0.,double(eqLeft[i]),double(eqRight[i])}));
  return reach;
 }
 // Points in even steps on the log axis would cut off a peak that falls between two of them (up to 1.4 dB at Q 20 and +30 dB). So the
 // point nearest to a band moves to the band, less than a pixel of the drawn curve; bands closer than one step take neighbouring points.
 void placeCurvePoints()noexcept {
  std::array<double,dsp::ParametricEQ::capacity> hz{};std::size_t n=0;
  for(const auto& b:bands)if(b.present&&b.frequency>lowHz&&b.frequency<highHz)hz[n++]=b.frequency;
  std::sort(hz.begin(),hz.begin()+std::ptrdiff_t(n));
  n=std::size_t(std::unique(hz.begin(),hz.begin()+std::ptrdiff_t(n))-hz.begin());
  constexpr int last=int(curvePoints)-1;
  const double octaves=std::log(highHz/lowHz);
  for(int i=0;i<=last;++i)curveHz[std::size_t(i)]=i==last?highHz:lowHz*std::exp(octaves*i/last);
  std::array<int,dsp::ParametricEQ::capacity> at{};
  for(std::size_t k=0;k<n;++k)at[k]=std::max(int(std::lround(std::log(hz[k]/lowHz)/octaves*last)),k?at[k-1]+1:1);
  for(std::size_t k=n,limit=std::size_t(last);k--;){at[k]=std::min(at[k],int(limit)-1);limit=std::size_t(at[k]);}
  for(std::size_t k=0;k<n;++k)curveHz[std::size_t(at[k])]=hz[k];
 }
 // The manual threshold of the STFT stage at hz (SpectralDynamics: tilt around 1 kHz). Adaptive has a level of its own for every bin.
 double spectralThresholdAt(double hz)const noexcept {return spectralThresholdDb+spectralTilt*std::log2(std::max(hz,20.)/1000.);}
 plugin::SpectralGainSnapshot spectral{};
 // Meters of pre L, pre R, post L, post R: amplitudes with display ballistics (LevelMeter). maximum and clip stay until clearMaxima().
 std::array<float,4> peaks{},rms{},held{},maximum{};
 std::array<bool,4> clip{};
 double correlation=0,sideFraction=0,detectorDb=-300,dynamicGainDb=0,thresholdDb=0;
 double limiterDb=0,limiterMaxDb=0;   // limiterDb holds a short reduction; limiterMaxDb is the deepest one since clearMaxima()
 std::uint64_t revision=0;
 unsigned graphGeneration=0;
 std::size_t dynamicSlot=0;
 bool eqValid=false,meterValid=false,stereoValid=false,dynamicValid=false;
 // What the gain column of the Dynamic page counts: the selected band, or in the Spectral Dynamics view the frequency changed most.
 struct GainColumn {bool active;int sign;double db;};
 GainColumn gainColumn(double bandRangeDb)const noexcept {
  if(!view.spectral)return {dynamicValid,bandRangeDb>0?1:-1,dynamicGainDb};
  const int sign=spectralRangeDb>0?1:-1;double most=0;
  if(spectralOn&&spectral.fftSize)for(const float db:spectral.gainDb)if(std::isfinite(db)&&sign*db>sign*most)most=db;
  return {spectralOn,sign,most};
 }
 // phase: the filters that run in Natural or Linear Phase. With them the total is what is heard, also where a short filter misses a narrow
 // bass band; the bands show what is set. Without them the total is the product of the bands.
 bool sampleEQ(const plugin::PluginConfig& config,double fs,const plugin::EQTelemetry* telemetry=nullptr,const GraphView* graphView=nullptr,const plugin::SignalChain::PhaseBank* phase=nullptr,CurveCache* cache=nullptr) {
  const auto own=cache?nullptr:std::make_unique<CurveCache>();
  auto& kept=cache?*cache:*own;
  kept.valid_=false;kept.count_=0;
  // Prepare coefficient-only plans once per snapshot. No DSP runtime state is read.
  using EQ=dsp::ParametricEQ;
  eqValid=false;
  if(!std::isfinite(fs)||fs<=40)return false;
  eqHighHz=std::min(20000.,fs*.49);
  if(eqHighHz<=20)return false;
  if(graphView)view=*graphView;
  view.window(eqHighHz,lowHz,highHz);
  spectralOn=config.advanced.spectralFFT!=0&&!config.advanced.spectral.bypass;spectralDelta=spectralOn&&config.advanced.spectral.delta;
  spectralLowHz=config.advanced.spectral.lowHz;spectralHighHz=config.advanced.spectral.highHz;spectralThresholdDb=config.advanced.spectral.thresholdDb;spectralRangeDb=config.advanced.spectral.rangeDb;
  spectralTilt=config.advanced.spectral.tiltDbPerOct;spectralAdaptive=config.advanced.spectral.autoThreshold;
  EQ::PreparedBank plans{};
  const bool linear=config.advanced.linearPhaseTaps!=0,phaseMode=linear||config.advanced.naturalPhaseTaps!=0;
  const auto respond=[=](const EQ::PreparedBand& plan,double hz,std::complex<double> z1){return phaseMode?EQ::phaseModeResponse(plan,hz,linear):EQ::preparedResponse(plan,hz,z1);};
  const auto unit=[fs](double hz){return std::polar(1.,-2*dsp::pi*hz/fs);};
  CoveredBands::Shapes rangeShape{};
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
   curve.present=(bool(b)&&!factoryVacant)||(d&&d->enabled);curve.enabled=b&&b->enabled;curve.dynamic=d&&d->enabled&&dsp::dynamicType(d->type);curve.id=b?b->id:0;
   if(!curve.present)continue;
   using Type=dsp::FilterType;
   const bool cut=b&&(b->type==Type::LowCut||b->type==Type::HighCut);
   curve.staticQ=b&&dsp::usesQ(*b);
   if(b&&!EQ::prepareBand(fs,*b,plans[slot],config.staticGainScale,linear))return false;
   curve.frequency=b?b->frequency:d->frequency;curve.q=b?b->q:1.0;
   if(b){curve.type=b->type;curve.gain=b->gain;curve.brickwall=cut&&b->brickwall;curve.slope=b->type==Type::FlatTilt?b->tiltSlope:cut?b->cutSlope:0;}
   EQ::PreparedBand marker=plans[slot];
   if(b&&!b->enabled&&!curve.dynamic){   // the plan of a band that is switched off is flat; its marker stays where its settings put it
    auto on=*b;on.enabled=true;
    if(!EQ::prepareBand(fs,on,marker,config.staticGainScale,linear))marker=plans[slot];   // e.g. a Brickwall that waits for the linear phase
   }
   curve.markerDb=toDb(respond(marker,curve.frequency,unit(curve.frequency)));
   if(curve.dynamic){
    curve.rangeDb=d->rangeDb;
    if(!std::isfinite(curve.rangeDb))return false;
    auto& moving=kept.moving_[kept.count_++];moving.slot=slot;moving.config=dsp::behindBand(*d,b,config.staticGainScale);
    rangeShape[slot]=dsp::DynamicEQ::shape(fs,moving.config,curve.rangeDb);
    if(!rangeShape[slot])return false;
   }
  }
  kept.covered_.find(config,plans,rangeShape,fs,respond);   // over the whole range, whatever the zoom shows
  for(std::size_t slot=0;slot<bands.size();++slot)bands[slot].coveredBy=kept.covered_.by[slot];
  placeCurvePoints();
  const auto* phaseTotal=phase&&cache?&kept.read(*phase,curveHz):nullptr;
  for(std::size_t i=0;i<curvePoints;++i){
   const auto hz=curveHz[i];
   const auto z1=kept.z1_[i]=unit(hz);
   auto& combined=kept.fixed_[i];combined={};
   for(std::size_t slot=0;slot<bands.size();++slot){
    auto& curve=bands[slot];
    if(!curve.enabled&&!curve.dynamic)continue;
    // Band curves show the scalar response of the affected component, while
    // the total preserves the actual ordered L/R routing matrix.
    const auto h=respond(plans[slot],hz,z1);
    curve.base[i]=curve.live[i]=curve.range[i]=float(toDb(h));
    if(rangeShape[slot])curve.range[i]=float(toDb(h*rangeShape[slot]->response(z1)));
    if(curve.enabled&&!phaseTotal)combined=EQ::cascadeResponse(combined,h,config.bands[slot]->placement);
   }
   if(phaseTotal)combined=(*phaseTotal)[i];
  }
  kept.fs_=fs;kept.phase_=phase!=nullptr;kept.valid_=true;
  if(!drawDynamics(telemetry,kept,true))return false;
  ++revision;return true;
 }
 // The settings are those of the last sampleEQ with this cache (CurveCache::current): only the gains that moved since are drawn again.
 bool followDynamics(const plugin::EQTelemetry& telemetry,CurveCache& cache) noexcept {return cache.valid_&&drawDynamics(&telemetry,cache,false);}
 static constexpr double reductionHoldSeconds=.5;
 // seconds: the time since the last read, for the hold of the limiter reduction.
 void read(const plugin::EQTelemetry& t,const plugin::PluginConfig& config,std::size_t slot=0,double seconds=0) noexcept {
  spectral=t.spectral.fftSize==config.advanced.spectralFFT?t.spectral:plugin::SpectralGainSnapshot{};
  dynamicSlot=std::min(slot,config.dynamics.size()-1);
  const auto& band=t.dynamic[dynamicSlot];
  detectorDb=band.detectorDb;dynamicGainDb=band.appliedGainDb;
  thresholdDb=band.effectiveThresholdDb;dynamicValid=config.dynamics[dynamicSlot]&&config.dynamics[dynamicSlot]->enabled&&dsp::dynamicType(config.dynamics[dynamicSlot]->type);
  const double reduction=std::pow(10.,-std::min(t.limiter.leftReductionDb,t.limiter.rightReductionDb)/20);   // as an amplitude above 1
  limiterDb=-20*std::log10(std::max(1.,reduction_.update(reduction,seconds,reductionHoldSeconds)));
  limiterMaxDb=std::min(limiterMaxDb,limiterDb);++revision;
 }
 void packet(const plugin::AnalyzerPacket& p,double fs)noexcept{
  const float* chans[]={p.preL.data(),p.preR.data(),p.postL.data(),p.postR.data()};
  for(unsigned c=0;c<4;++c)if(levels_[c].push(chans[c],p.frames,fs))showLevel(c);
  if(stereo_.push(p.postL.data(),p.postR.data(),p.frames,fs)){stereoValid=stereo_.valid();correlation=stereo_.correlation();sideFraction=stereo_.sideFraction();}
  meterValid=true;++revision;
 }
 void clearMaxima()noexcept{
  for(unsigned c=0;c<4;++c){levels_[c].clearMaximum();showLevel(c);}
  limiterMaxDb=0;reduction_.reset();++revision;
 }
private:
 static double toDb(std::complex<double> h)noexcept{return 10*std::log10(std::max(1e-30,std::norm(h)));}
 static constexpr double redrawDb=.005;   // far below a pixel, also in the narrowest display range
 bool drawDynamics(const plugin::EQTelemetry* telemetry,CurveCache& c,bool all) noexcept {
  using EQ=dsp::ParametricEQ;
  bool moved=all;eqValid=false;
  for(std::size_t k=0;k<c.count_;++k){
   auto& m=c.moving_[k];auto& curve=bands[m.slot];
   curve.gainDb=telemetry?telemetry->dynamic[m.slot].appliedGainDb:0;
   if(!all&&std::abs(curve.gainDb-m.drawnDb)<redrawDb)continue;
   const auto shape=std::isfinite(curve.gainDb)?dsp::DynamicEQ::shape(c.fs_,m.config,curve.gainDb):std::nullopt;
   if(!shape){c.valid_=false;return false;}
   m.drawnDb=curve.gainDb;moved=true;
   for(std::size_t i=0;i<curvePoints;++i){
    m.live[i]=shape->response(c.z1_[i]);
    curve.live[i]=std::max(-300.f,curve.base[i]+10*std::log10(std::max(1e-30f,float(std::norm(m.live[i])))));
   }
  }
  if(moved)for(std::size_t i=0;i<curvePoints;++i){
   // A stereo gain is one factor of the whole matrix; the others keep their order.
   std::complex<double> stereo=1;auto total=c.fixed_[i];
   for(std::size_t k=0;k<c.count_;++k){
    const auto& m=c.moving_[k];
    if(m.config.placement==dsp::Placement::Stereo)stereo*=m.live[i];else total=EQ::cascadeResponse(total,m.live[i],m.config.placement);
   }
   eqLeft[i]=toDb(total.ll*stereo);eqRight[i]=toDb(total.rr*stereo);
  }
  return eqValid=true;
 }
 std::array<dsp::LevelMeter,4> levels_{};dsp::CorrelationMeter stereo_{};dsp::PeakBallistics reduction_{};
 void showLevel(unsigned c)noexcept{const auto& m=levels_[c];peaks[c]=float(m.peak());rms[c]=float(m.rms());held[c]=float(m.held());maximum[c]=float(m.maximum());clip[c]=m.clipped();}
};
// The value that a "%+.1f dB" text prints: a resting reduction reads +0.0, not -0.0.
inline double shownDb(double db){return std::abs(db)<.05?0:db;}
// The graph's readout of the selected band: the values its dials show, and only those its filter type uses.
inline std::string bandReadout(std::size_t slot,const DisplayTelemetry::BandCurve& band){
 using Type=dsp::FilterType;
 char part[48];
 if(band.frequency>=1000.)std::snprintf(part,sizeof part,"B%zu  %.2f kHz",slot+1,band.frequency/1000.);
 else std::snprintf(part,sizeof part,"B%zu  %.0f Hz",slot+1,band.frequency);
 std::string text=part;part[0]=0;
 switch(band.type){
  case Type::Bell:case Type::LowShelf:case Type::HighShelf:case Type::TiltShelf:std::snprintf(part,sizeof part,"  %+.1f dB",shownDb(band.gain));break;
  case Type::FlatTilt:std::snprintf(part,sizeof part,"  %+.1f dB/oct",shownDb(band.slope));break;
  case Type::LowCut:case Type::HighCut:
   if(band.brickwall)std::snprintf(part,sizeof part,"  Brickwall");
   else if(band.slope>0)std::snprintf(part,sizeof part,"  %g dB/oct",band.slope);
   break;
  default:break;
 }
 text+=part;
 if(band.staticQ){std::snprintf(part,sizeof part,"  Q %.2f",band.q);text+=part;}
 return text;
}
// The line below it, empty for a band that does something.
inline std::string bandNote(const DisplayTelemetry::BandCurve& band){return band.coveredBy<0?std::string{}:"Little effect: Band "+std::to_string(band.coveredBy+1)+" cuts here";}
}


// Advanced host settings (HostAdvanced.h, StoppedSwap.h, AutoGainMeasure.h) and the signal chain paths they switch on.
// Each new function is proven on audio: brickwall slope, listen of the detector signal, M/S monitor, oversampling latency report,
// spectral dynamics, dither, gain scale, auto gain, live edits of a linear-phase configuration.
#include <SDKAdapter/HostParams.h>
#include <SDKAdapter/DisplayTelemetry.h>
#include <SDKAdapter/StoppedSwap.h>
#include <SDKAdapter/AutoGainMeasure.h>
#include <iostream>
#include <thread>
#include <atomic>
#include <cmath>
#include <vector>
using namespace synthyboy;
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": "#x"\n";return 1;}}while(0)
namespace {
constexpr double fs=48000,kPi=3.14159265358979323846;
using Engine=plugin::EQEngine;
// RMS of channel `channel` over the last `measure` samples of a run of `total` samples of a two-channel signal (amp * sin at hz on the left, `rightSign` * that on the right).
struct Result {double left=0,right=0;bool ok=true;std::vector<float> l;};
Result run(Engine& e,double hz,double amp,double rightSign,std::size_t total=14000,std::size_t measure=4000){
 Result r;std::vector<float> l(total),rr(total);
 for(std::size_t i=0;i<total;++i){const float v=float(amp*std::sin(2*kPi*hz*double(i)/fs));l[i]=v;rr[i]=float(rightSign)*v;}
 for(std::size_t at=0;at<total&&r.ok;at+=256){const auto n=std::min<std::size_t>(256,total-at);r.ok=e.process(l.data()+at,rr.data()+at,n);}
 double a=0,b=0;for(std::size_t i=total-measure;i<total;++i){a+=double(l[i])*l[i];b+=double(rr[i])*rr[i];}
 r.left=std::sqrt(a/measure);r.right=std::sqrt(b/measure);r.l=l;return r;
}
double db(double x){return 20*std::log10(std::max(x,1e-12));}
// What the display gets after a run: the queue is full by then, so two more blocks of the same tone give the present state.
plugin::EQTelemetry present(Engine& e,double hz,double amp){
 plugin::EQTelemetry t{},last{};while(e.pollTelemetry(t)){}
 run(e,hz,amp,1,512,256);while(e.pollTelemetry(t))last=t;return last;
}
plugin::PluginConfig cutConfig(double hz,double slope,bool brickwall,std::size_t taps){
 plugin::PluginConfig c;dsp::BandConfig b;b.type=dsp::FilterType::HighCut;b.frequency=hz;b.cutSlope=slope;b.brickwall=brickwall;c.bands[0]=b;c.advanced.linearPhaseTaps=taps;return c;
}
dsp::LimiterConfig maximumLimiter(){dsp::LimiterConfig m;m.enabled=true;m.mode=dsp::LimiterMode::TruePeak;m.lookaheadMs=dsp::limiter_parameters::lookaheadMax;return m;}
}
int main(){
 using namespace mpc;
 // A per-band tilt slope survives the plugin state codec and restores to the same host slot.
 {
  plugin::PluginConfig c;c.bands[5]=dsp::BandConfig{};c.bands[5]->type=dsp::FilterType::FlatTilt;
  ExtraHostValues extras{};for(auto& e:extras)e=factoryExtras();
  auto values=factoryExtras2All();values[5][FlatTiltSlope]=slotNorm(FlatTiltSlope,3.0f);
  CHECK(applyExtraHost2(c,extras,values)&&c.bands[5]->tiltSlope==3.0);
  const auto saved=plugin::encodePluginState(fs,c);CHECK(saved);
  const auto restored=plugin::decodePluginState(fs,*saved);CHECK(restored&&restored->bands[5]->tiltSlope==3.0);
  auto host=factoryExtras2All();encodeExtras2(*restored,host);CHECK(host==values);
  dsp::ParametricEQ::PreparedBand plan;CHECK(dsp::ParametricEQ::prepareBand(fs,*restored->bands[5],plan));
  CHECK(std::abs(db(std::abs(dsp::ParametricEQ::preparedResponse(plan,c.bands[5]->frequency*2.0)))-3.0)<0.2);
 }
 // ---- structural request <-> advanced config
 {
  AdvValues v=advDefaults();
  CHECK(structuralFrom(v)==Structural{});
  // A character runs at 2x unless another choice was made; a clean output has nothing to oversample and leaves the choice alone.
  auto character=v;character[OutCharacter]=advNorm(OutCharacter,1);CHECK(structuralFrom(character).oversampling==2);
  character[OutOversampling]=0;CHECK(structuralFrom(character).oversampling==1);
  character[OutOversampling]=advNorm(OutOversampling,2);character[OutCharacter]=0;CHECK(structuralFrom(character)==Structural{});
  encodeStructural(plugin::AdvancedConfig{},character);CHECK(advChoice(character,OutOversampling)==2);
  v[PhaseMode]=advNorm(PhaseMode,2);v[PhaseQuality]=advNorm(PhaseQuality,3);v[SpectralEnabled]=1;v[SpectralFft]=advNorm(SpectralFft,1);v[OutCharacter]=advNorm(OutCharacter,2);v[OutOversampling]=advNorm(OutOversampling,2);
  const auto s=structuralFrom(v);
  CHECK(s.linearTaps==16383&&s.naturalTaps==0&&s.spectralFft==1024&&s.character==dsp::CharacterMode::Warm&&s.oversampling==4);
  plugin::AdvancedConfig a;CHECK(!(structuralOf(a)==s));applyStructural(a,s);CHECK(structuralOf(a)==s);
  v[PhaseMode]=advNorm(PhaseMode,1);CHECK(structuralFrom(v).naturalTaps==129&&structuralFrom(v).linearTaps==0);
 }
 // ---- reported latency: only active stages add delay, the budget equals the engine latency, and oversampling shows in it only with a non-clean character
 {
  struct Case {std::size_t linear,spectral;dsp::CharacterMode character;unsigned oversampling;};
  const Case cases[]={{0,0,dsp::CharacterMode::Clean,1},{255,0,dsp::CharacterMode::Clean,1},{2047,0,dsp::CharacterMode::Clean,1},{0,512,dsp::CharacterMode::Clean,1},
                      {0,0,dsp::CharacterMode::Subtle,1},{0,0,dsp::CharacterMode::Subtle,2},{0,0,dsp::CharacterMode::Warm,4},{255,1024,dsp::CharacterMode::Warm,2}};
  for(const auto& k:cases){
   plugin::PluginConfig c;c.advanced.linearPhaseTaps=k.linear;c.advanced.spectralFFT=k.spectral;c.advanced.character=k.character;c.advanced.oversampling=k.oversampling;c.limiter=maximumLimiter();
   const auto engine=plugin::prepareEngine(fs,c);CHECK(engine);
   CHECK(engine->latency()==latencyBudget(fs,c));
   plugin::PresetManager manager(fs,c,latencyBudget(fs,c));CHECK(manager.latency()==engine->latency()&&!manager.latencyPending());
   c.limiter={};CHECK(latencyBudget(fs,c)==advancedLatency(c.advanced)&&plugin::prepareEngine(fs,c)->latency()==latencyBudget(fs,c));
  }
  CHECK(latencyBudget(fs,plugin::PluginConfig{})==0);
  for(const double ms:{1.,7.5}){
   plugin::PluginConfig c;c.limiter.lookaheadMs=ms;c.limiter.mode=dsp::LimiterMode::TruePeak;CHECK(latencyBudget(fs,c)==0);
   const auto samples=static_cast<std::size_t>(std::llround(ms*.001*fs));
   c.limiter.enabled=true;CHECK(latencyBudget(fs,c)==samples+dsp::TruePeakInterpolator::support);
   c.limiter.mode=dsp::LimiterMode::SamplePeak;CHECK(latencyBudget(fs,c)==samples);
  }
  plugin::AdvancedConfig off,on;off.character=on.character=dsp::CharacterMode::Subtle;off.oversampling=1;on.oversampling=2;
  CHECK(advancedLatency(off)==0&&advancedLatency(on)==47&&latencyBreakdown(on,1047).character==47&&latencyBreakdown(on,1047).other==1000);
  plugin::AdvancedConfig lin;lin.linearPhaseTaps=1023;lin.spectralFFT=2048;const auto info=latencyBreakdown(lin,5000);CHECK(info.phase==511&&info.spectral==2048&&info.other==5000-511-2048);
  plugin::AdvancedConfig natural;natural.naturalPhaseTaps=129;CHECK(advancedLatency(natural)==64&&latencyBreakdown(natural,64).phase==64&&latencyBreakdown(natural,64).other==0);
 }
 // ---- the drawn total is what the phase modes put out: narrow bass bands, Left and Mid routing, and again after a live edit
 for(const auto taps:{std::size_t(0),std::size_t(1023),std::size_t(4095)}){
  plugin::PluginConfig c;(taps?c.advanced.linearPhaseTaps:c.advanced.naturalPhaseTaps)=taps?taps:naturalTaps;
  const auto put=[&](std::size_t slot,double hz,double gain,double q,dsp::Placement where){dsp::BandConfig b;b.type=dsp::FilterType::Bell;b.frequency=hz;b.gain=gain;b.q=q;b.placement=where;c.bands[slot]=b;};
  put(0,30,12,1,dsp::Placement::Stereo);put(1,100,12,8,dsp::Placement::Left);put(2,5000,-9,2,dsp::Placement::Mid);
  plugin::PresetManager m(fs,c,latencyBudget(fs,c));
  const auto curve=std::make_unique<CurveCache>();
  const auto worst=[&]{
   const std::size_t n=65536;std::vector<float> l(n),r(n);l[0]=1;
   for(std::size_t i=0;i<n;i+=256)if(!m.process(l.data()+i,r.data()+i,256))return 1e9;
   DisplayTelemetry d;if(!m.phaseBank()||!d.sampleEQ(m.running(),fs,nullptr,nullptr,m.phaseBank(),curve.get()))return 1e9;
   double error=0;
   for(std::size_t i=0;i<d.curveHz.size();i+=3){
    const auto step=std::polar(1.,-2*dsp::pi*d.curveHz[i]/fs);std::complex<double> z=1,sum=0;
    for(std::size_t k=0;k<n;++k){sum+=double(l[k])*z;z*=step;if(k%1024==1023)z/=std::abs(z);}
    error=std::max(error,std::abs(20*std::log10(std::abs(sum))-d.eqLeft[i]));
   }
   return error;
  };
  CHECK(worst()<.1);
  c=m.state();c.bands[0]->gain=-12;c.bands[1]->frequency=60;CHECK(m.commitLivePadded(c));
  std::vector<float> l(256),r(256);for(int i=0;i<400&&(i<100||!m.acceptsPaddedEdit());++i)m.process(l.data(),r.data(),256);
  CHECK(worst()<.1);
 }
 // ---- brickwall and fine slopes are steeper than the 96 dB/oct Butterworth (needs the stopped linear-phase design)
 {
  auto steep=plugin::prepareEngine(fs,cutConfig(2000,96,false,0));auto brick=plugin::prepareEngine(fs,cutConfig(2000,0,true,2047));auto fine=plugin::prepareEngine(fs,cutConfig(2000,45,false,2047));
  CHECK(steep&&brick&&fine);
  const auto a=run(*steep,2300,.5,1),b=run(*brick,2300,.5,1);
  const auto inBand=run(*brick,1000,.5,1);
  CHECK(a.ok&&b.ok&&inBand.ok);
  CHECK(db(b.left/(.5/std::sqrt(2.)))<db(a.left/(.5/std::sqrt(2.)))-10);   // brickwall: at least 10 dB below the 96 dB/oct Butterworth 15 % above the corner
  CHECK(db(inBand.left/(.5/std::sqrt(2.)))>-1);                            // pass band intact
  auto shallow=plugin::prepareEngine(fs,cutConfig(2000,12,false,2047));CHECK(shallow);
  const auto s12=run(*shallow,3000,.5,1),s45=run(*fine,3000,.5,1);CHECK(s12.ok&&s45.ok&&s45.left<s12.left);   // a 45 dB/oct fractional slope attenuates more than 12 dB/oct
  // without the stopped linear design the engine refuses both
  CHECK(!plugin::prepareEngine(fs,cutConfig(2000,0,true,0)));CHECK(!plugin::prepareEngine(fs,cutConfig(2000,45,false,0)));
 }
 // ---- applyExtraHost2: slope grid, brickwall, sidechain filters, round trip
 {
  plugin::PluginConfig c=cutConfig(2000,0,false,255);c.dynamics[0]=dsp::DynamicConfig{};
  ExtraHostValues extras{};for(auto& e:extras)e=factoryExtras();Extra2Values e2=factoryExtras2All();
  e2[0][CutMode]=1;
  CHECK(applyExtraHost2(c,extras,e2)&&c.bands[0]->brickwall);
  encodeExtras2(c,e2);CHECK(e2[0][CutMode]==1.f);
  c.advanced.linearPhaseTaps=0;CHECK(applyExtraHost2(c,extras,e2)&&!c.bands[0]->brickwall);   // without the linear design the request falls back
  CHECK(slopeRequestPending(c,e2));
  e2[0][CutMode]=0;e2[0][CutSlopeFine]=slotNorm(CutSlopeFine,2);   // 9 dB/oct
  CHECK(slopeRequestPending(c,e2)&&applyExtraHost2(c,extras,e2)&&c.bands[0]->cutSlope==12);
  c.advanced.linearPhaseTaps=255;CHECK(!slopeRequestPending(c,e2)&&applyExtraHost2(c,extras,e2)&&c.bands[0]->cutSlope==9);
  Extra2Values back=factoryExtras2All();encodeExtras2(c,back);CHECK(back[0][CutSlopeFine]==e2[0][CutSlopeFine]);
  // Selecting Q must clear a previous fine slope in both the engine and host snapshot.
  e2[0][CutSlopeFine]=0;
  CHECK(applyExtraHost2(c,extras,e2)&&c.bands[0]->cutSlope==0&&!c.bands[0]->brickwall);
  encodeExtras2(c,back);CHECK(back[0][CutSlopeFine]==0&&!slopeRequestPending(c,back));
  e2[0][ScHpf]=slotNorm(ScHpf,500);e2[0][ScLpf]=slotNorm(ScLpf,8000);
  CHECK(applyExtraHost2(c,extras,e2)&&std::abs(c.dynamics[0]->highPassHz-500)<1&&std::abs(c.dynamics[0]->lowPassHz-8000)<8);
  e2[0][ScHpf]=slotNorm(ScHpf,1500);e2[0][ScLpf]=slotNorm(ScLpf,1200);
  CHECK(applyExtraHost2(c,extras,e2)&&std::abs(c.dynamics[0]->highPassHz-1500)<2&&std::abs(c.dynamics[0]->lowPassHz-1200)<2);   // both cuts run with the values the dials show
  e2[0][ScHpf]=0;e2[0][ScLpf]=1;
  CHECK(applyExtraHost2(c,extras,e2)&&c.dynamics[0]->highPassHz==0&&c.dynamics[0]->lowPassHz==0);
 }
 // ---- listen: the detector signal (sidechain HPF / LPF) replaces the monitor path
 {
  plugin::PluginConfig c;dsp::BandConfig b;b.frequency=1000;c.bands[0]=b;
  dsp::DynamicConfig d;d.frequency=1000;d.enabled=true;d.highPassHz=2000;d.trigger=dsp::TriggerMode::Free;c.dynamics[0]=d;
  auto plain=plugin::prepareEngine(fs,c),heard=plugin::prepareEngine(fs,c);CHECK(plain&&heard);
  CHECK(heard->enqueueSidechainListen(0));
  const auto lowPlain=run(*plain,200,.5,1),lowHeard=run(*heard,200,.5,1);
  CHECK(lowPlain.ok&&lowHeard.ok&&lowHeard.left<lowPlain.left*.05);   // 200 Hz sits far below the 2 kHz detector HPF
  auto heard2=plugin::prepareEngine(fs,c);CHECK(heard2&&heard2->enqueueSidechainListen(0));
  const auto highHeard=run(*heard2,8000,.5,1);CHECK(highHeard.ok&&highHeard.left>.5/std::sqrt(2.)*.8);   // 8 kHz passes the detector filter
 }
 // ---- the shown dynamic gain is the gain the tone gets: compression by 0.75 of the 12 dB above the threshold
 {
  plugin::PluginConfig c;dsp::BandConfig b;b.frequency=1000;c.bands[0]=b;
  dsp::DynamicConfig d;d.frequency=1000;d.enabled=true;d.thresholdDb=-24;d.ratio=4;d.kneeDb=0;d.releaseMs=1000;
  const double amp=std::pow(10.,-12./20);
  for(const double range:{-20.,20.,-6.}){
   d.rangeDb=range;c.dynamics[0]=d;
   auto e=plugin::prepareEngine(fs,c);CHECK(e);
   const auto out=run(*e,1000,amp,1,48000,4800);CHECK(out.ok);
   const double heard=db(out.left)-db(amp/std::sqrt(2.));
   DisplayTelemetry shown;shown.read(present(*e,1000,amp),c,0);
   CHECK(shown.dynamicValid&&std::abs(shown.detectorDb+12)<.3&&shown.thresholdDb==-24);
   CHECK(std::abs(std::abs(heard)-std::min(9.,std::abs(range)))<.3&&heard*range>0&&std::abs(shown.dynamicGainDb-heard)<.1);
  }
 }
 // ---- the spectral columns: every column inside the band shows the bin it lies in, at each FFT size, and a tone only its own
 for(const std::size_t size:{512u,1024u,2048u,4096u,8192u}){
  plugin::PluginConfig c;c.advanced.spectralFFT=size;c.advanced.spectral.thresholdDb=-180;c.advanced.spectral.rangeDb=-6;c.advanced.spectral.attackMs=0;
  auto e=plugin::prepareEngine(fs,c);CHECK(e);
  std::vector<float> l(8*size),r;unsigned seed=1;
  for(auto& x:l){seed=seed*1664525u+1013904223u;x=float(double(seed)/4294967296.-.5);}
  r=l;
  for(std::size_t at=0;at<l.size();at+=256)CHECK(e->process(l.data()+at,r.data()+at,256));
  DisplayTelemetry shown;shown.read(present(*e,1000,.25),c,0);CHECK(shown.spectral.fftSize==size);
  for(const float gain:shown.spectral.gainDb)CHECK(gain==-6.f);
  auto& q=c.advanced.spectral;q.thresholdDb=-30;q.rangeDb=-20;q.ratio=2;
  auto tone=plugin::prepareEngine(fs,c);CHECK(tone);
  const double hz=fs/size*std::round(3000.*size/fs),amp=std::pow(10.,-12./20);
  const auto out=run(*tone,hz,amp,1,16*size,2*size);CHECK(out.ok);
  shown.read(present(*tone,hz,amp),c,0);
  double peak=0;std::size_t at=0;
  for(std::size_t i=0;i<shown.spectral.columns;++i)if(shown.spectral.gainDb[i]<peak){peak=shown.spectral.gainDb[i];at=i;}
  CHECK(std::abs(peak+9)<.1&&shown.spectral.edgeHz(at)<=hz*1.03&&shown.spectral.edgeHz(at+1)>=hz*.97);   // half of the 18 dB above the threshold
  CHECK(shown.spectral.gainDb[10]==0&&shown.spectral.gainDb[95]==0);
  const double heard=db(out.left)-db(amp/std::sqrt(2.));CHECK(heard<-6&&heard>-9.1);   // the bins beside the peak bin are lowered less
 }
 // ---- the threshold line of the Dynamic page follows Tilt
 {
  plugin::PluginConfig c;c.advanced.spectralFFT=1024;c.advanced.spectral.thresholdDb=-40;c.advanced.spectral.tiltDbPerOct=3;
  DisplayTelemetry shown;CHECK(shown.sampleEQ(c,fs)&&!shown.spectralAdaptive);
  CHECK(shown.spectralThresholdAt(1000)==-40&&std::abs(shown.spectralThresholdAt(4000)+34)<1e-9&&std::abs(shown.spectralThresholdAt(500)+43)<1e-9);
  c.advanced.spectral.autoThreshold=true;CHECK(shown.sampleEQ(c,fs)&&shown.spectralAdaptive);
 }
 // ---- monitor: L / R / M / S replace both channels
 {
  struct Case {dsp::OutputMonitor mode;double rightSign;double expectLeft,expectRight;};
  const double rmsOne=.5/std::sqrt(2.);
  const Case cases[]={{dsp::OutputMonitor::Mid,-1,0,0},{dsp::OutputMonitor::Side,-1,rmsOne,rmsOne},{dsp::OutputMonitor::Left,0,rmsOne,rmsOne},{dsp::OutputMonitor::Right,0,0,0},{dsp::OutputMonitor::Off,0,rmsOne,0}};
  for(const auto& k:cases){
   plugin::PluginConfig c;c.output.monitor=k.mode;auto e=plugin::prepareEngine(fs,c);CHECK(e);
   const auto r=run(*e,1000,.5,k.rightSign,6000,2000);
   CHECK(r.ok&&std::abs(r.left-k.expectLeft)<.01&&std::abs(r.right-k.expectRight)<.01);
  }
 }
 // ---- spectral dynamics changes the audio; gain scale; dither; auto gain
 {
  plugin::PluginConfig off;plugin::PluginConfig on;on.advanced.spectralFFT=1024;on.advanced.spectral.thresholdDb=-40;on.advanced.spectral.rangeDb=-20;on.advanced.spectral.ratio=4;
  auto a=plugin::prepareEngine(fs,off),b=plugin::prepareEngine(fs,on);CHECK(a&&b);
  const auto plain=run(*a,1000,.5,1,24000,4000),spectral=run(*b,1000,.5,1,24000,4000);
  CHECK(plain.ok&&spectral.ok&&spectral.left<plain.left*.8);
  plugin::PluginConfig bell;dsp::BandConfig bb;bb.frequency=1000;bb.gain=12;bell.bands[0]=bb;
  auto full=plugin::prepareEngine(fs,bell);bell.staticGainScale=50;auto half=plugin::prepareEngine(fs,bell);CHECK(full&&half);
  const auto f=run(*full,1000,.1,1),h=run(*half,1000,.1,1);CHECK(std::abs((db(f.left)-db(h.left))-6)<.6);   // 12 dB bell at 50 % scale = 6 dB
  plugin::PluginConfig dither;dither.ditherBits=16;auto q=plugin::prepareEngine(fs,dither);CHECK(q);
  const auto d=run(*q,1000,.3,1,4000,2000);CHECK(d.ok);
  for(std::size_t i=2000;i<4000;++i){const double scaled=double(d.l[i])*32768.;CHECK(std::abs(scaled-std::round(scaled))<1e-3);}
  auto n=plugin::prepareEngine(fs,plugin::PluginConfig{});const auto clean=run(*n,1000,.3,1,4000,2000);
  bool any=false;for(std::size_t i=2000;i<4000;++i){const double scaled=double(clean.l[i])*32768.;if(std::abs(scaled-std::round(scaled))>1e-3)any=true;}CHECK(any);
 }
 {
  plugin::PluginConfig c;dsp::BandConfig bb;bb.frequency=1000;bb.gain=6;c.bands[0]=bb;
  AdvValues v=advDefaults();
  CHECK(applyAutoGain(c,v,fs,0)&&c.output.autoGainDb==0&&!c.autoGainEnabled&&c.autoGainMode==0);                      // switch off
  AdvValues enc=advDefaults();encodeAdv(c,enc);CHECK(enc[OutAutoGain]==0.f&&enc[OutAutoGainMode]==0.f);
  v[OutAutoGain]=1;CHECK(applyAutoGain(c,v,fs,0)&&c.autoGainEnabled&&c.autoGainMode==0&&c.output.autoGainDb<-.2&&c.output.autoGainDb>-6);   // estimated: the boost is given back
  encodeAdv(c,enc);CHECK(enc[OutAutoGain]==1.f&&enc[OutAutoGainMode]==0.f);
  v[OutAutoGainMode]=1;CHECK(applyAutoGain(c,v,fs,-3.5)&&c.autoGainEnabled&&c.autoGainMode==1&&c.output.autoGainDb==-3.5);   // measured value
  encodeAdv(c,enc);CHECK(enc[OutAutoGain]==1.f&&enc[OutAutoGainMode]==1.f);
  CHECK(applyAutoGain(c,v,fs,40)&&c.output.autoGainDb==dsp::autogain_parameters::compensationMax);
 }
 // ---- measured auto gain: filter input 6 dB louder than filter output -> +6 dB; the input tap is aligned by the filter latency
 {
  AutoGainMeasure m(fs);m.start();plugin::AnalyzerPacket p;p.filterLatency=64;
  for(std::size_t packet=0;packet<2500;++packet){
   for(std::size_t i=0;i<plugin::AnalyzerPacket::frames;++i){
    const double t=double(packet*plugin::AnalyzerPacket::frames+i);
    p.filterInL[i]=p.filterInR[i]=float(.5*std::sin(2*kPi*440*t/fs));
    p.filterOutL[i]=p.filterOutR[i]=float(.25*std::sin(2*kPi*440*(t-64)/fs));
   }
   m.consume(p);
  }
  const auto c=m.compensationDb();CHECK(c&&std::abs(*c-6.02)<.3);
 }
 // ---- the measurement sees the filters only: input gain, output gain, bypass, balance and limiter do not enter the result
 {
  plugin::PluginConfig c;dsp::BandConfig bell;bell.frequency=1000;bell.gain=6;c.bands[0]=bell;
  c.output.inputGainDb=-3;c.output.outputGainDb=-6;c.output.autoGainDb=-2;c.output.balance=.6;c.output.bypass=true;
  auto live=plugin::prepareEngine(fs,c);CHECK(live);live->configureAnalyzerStopped(true);
  AutoGainMeasure m(fs);m.start();std::array<float,128> l{},r{};plugin::AnalyzerPacket p;
  for(std::size_t block=0;block<750;++block){
   for(std::size_t i=0;i<l.size();++i)l[i]=r[i]=float(.1*std::sin(2*kPi*1000*double(block*l.size()+i)/fs));
   CHECK(live->process(l.data(),r.data(),l.size()));
   while(live->pollAnalyzer(p))m.consume(p);
  }
  const auto v=m.compensationDb();CHECK(v&&std::abs(*v+6)<.05);
 }
 // ---- hand-over to the audio thread only while stopped
 {
  int a=1,b=2;StoppedSwap<int> swap;swap.install(&a);
  CHECK(swap.acquire(true)==&a&&swap.offer(&b)&&!swap.offer(&a)&&swap.pending());
  CHECK(swap.acquire(false)==&a&&swap.pending()&&swap.takeRetired()==nullptr);   // playing: nothing is taken
  CHECK(swap.acquire(true)==&b&&!swap.pending()&&swap.takeRetired()==&a&&swap.takeRetired()==nullptr&&swap.active()==&b);
  CHECK(swap.offer(&a)&&swap.withdraw()==&a&&swap.withdraw()==nullptr&&swap.acquire(true)==&b);
 }
 // Race acquisition against withdrawal without freeing either sentinel.
 {
  int a=1,b=2;
  StoppedSwap<int> swap;
  constexpr int rounds=10000;
  std::atomic<int> start{0},done{0};
  int* seen=nullptr;
  std::thread audio([&]{
   for(int i=1;i<=rounds;++i){
    while(start.load()!=i)std::this_thread::yield();
    seen=swap.acquire(true);
    done.store(i);
   }
  });
  bool exclusive=true;
  for(int i=1;i<=rounds;++i){
   swap.install(&a);
   swap.offer(&b);
   start.store(i);
   if(i%2)std::this_thread::yield();
   auto* withdrawn=swap.withdraw();
   while(done.load()!=i)std::this_thread::yield();
   auto* retired=swap.takeRetired();
   exclusive&=withdrawn==&b ? seen==&a&&!retired : !withdrawn&&seen==&b&&retired==&a;
  }
  audio.join();
  CHECK(exclusive);
 }
 // ---- Link L+R
 {
  BandHostValues before;for(std::size_t i=0;i<before.size();++i)before[i]=hostFactory(i).band;
  const auto pack=[&](dsp::Placement p,double hz,double gain){dsp::BandConfig b;b.placement=p;b.frequency=hz;b.gain=gain;BandBinding::NormalizedBand n{};for(std::size_t i=0;i<n.size();++i)n[i]=float(BandBinding::read(b,plugin::bandFields[i].field).value_or(0.));return n;};
  before[0]=pack(dsp::Placement::Left,1000,3);before[1]=pack(dsp::Placement::Right,1000,3);before[2]=pack(dsp::Placement::Right,1000,3);
  auto after=before;
  std::size_t gainField=0;for(std::size_t i=0;i<plugin::bandFieldCount;++i)if(plugin::bandFields[i].field==plugin::BandParameter::Gain)gainField=i;
  after[0][gainField]=before[0][gainField]+.1f;
  auto linked=after;CHECK(mirrorLinked(linked,before)&&linked[1][gainField]==after[0][gainField]&&linked[2]==before[2]);   // the first matching partner follows
  auto odd=before;odd[1]=pack(dsp::Placement::Right,2000,3);odd[2]=odd[1];auto edited=odd;edited[0][gainField]+=.1f;auto copy=edited;CHECK(!mirrorLinked(copy,odd)&&copy==edited);   // no partner with equal values
  auto two=after;two[1][gainField]+=.1f;auto keep=two;CHECK(!mirrorLinked(keep,before)&&keep==two);   // two edits at once are not mirrored
 }
 // ---- a linear-phase configuration and a spectral parameter edit go live in the running engine
 {
  plugin::PluginConfig c=cutConfig(2000,12,false,1023);c.advanced.spectralFFT=512;
  plugin::PresetManager manager(fs,c,latencyBudget(fs,c));
  std::vector<float> l(256),r(256);
  const auto settle=[&]{for(int i=0;i<400&&!manager.acceptsPaddedEdit();++i)CHECK(manager.process(l.data(),r.data(),256));return manager.acceptsPaddedEdit()?0:1;};
  auto next=manager.state();next.bands[0]->frequency=3000;
  CHECK(manager.commitLivePadded(next));CHECK(settle()==0);CHECK(manager.state().bands[0]->frequency==3000);
  next=manager.state();next.advanced.spectral.thresholdDb=-50;
  CHECK(manager.commitLivePadded(next));CHECK(settle()==0);CHECK(manager.state().advanced.spectral.thresholdDb==-50);
  next=manager.state();next.advanced.spectralFFT=8192;   // another latency waits for a rebuild
  CHECK(manager.commitLivePadded(next)&&manager.state().advanced.spectralFFT==8192&&manager.running().advanced.spectralFFT==512&&manager.latency()==511+512);
  AdvValues shown=advDefaults();encodeAdv(manager.state(),shown);
  CHECK(structuralFrom(shown)==structuralOf(manager.state().advanced));
 }
 // ---- the output around a structural swap: out in one block, silent for the new latency, then in
 {
  SwapFade fade;std::array<float,64> l{},r{};float* io[]={l.data(),r.data(),nullptr};
  const auto fill=[&]{l.fill(1);r.fill(1);};
  fill();fade.in(io,3,64);CHECK(l[0]==1&&!fade.down());
  fill();fade.out(io,3,64);CHECK(fade.down()&&l[0]>.97f&&l[63]==0&&r[31]<.6f);
  fade.wait(100);fill();fade.in(io,3,64);CHECK(l[63]==0);
  fill();fade.in(io,3,64);CHECK(l[35]==0&&l[36]>0&&l[63]>l[40]);
  float last=l[63],step=0;for(int b=0;b<8;++b){fill();fade.in(io,3,64);for(const float v:l){step=std::max(step,std::abs(v-last));last=v;}}
  CHECK(last==1&&step<1.9f/256);
 }
 // Reset must leave the worker free to consume subsequent host edits.
 for(bool linear : {true,false}){
  plugin::PluginConfig c=cutConfig(2000,12,false,linear?255:0);
  if(!linear)c.advanced.naturalPhaseTaps=naturalTaps;
  plugin::PresetManager manager(fs,c,latencyBudget(fs,c));
  manager.resetAudioQuiescent();
  CHECK(manager.replay());
  std::vector<float> l(256),r(256);
  for(int i=0;i<400&&!manager.acceptsPaddedEdit();++i)CHECK(manager.process(l.data(),r.data(),256));
  CHECK(manager.acceptsPaddedEdit());
  auto next=manager.state();
  next.bands[0]->frequency=3000;
  CHECK(manager.commitLivePadded(next));
 }
 // ---- the history and the A/B store move to the Zero Latency rebuild, where a Brickwall entry runs with the plain slope and asks for Linear Phase
 {
  plugin::PluginConfig c=cutConfig(2000,0,true,2047);
  plugin::PresetManager old(fs,c,latencyBudget(fs,c));
  std::vector<float> l(256),r(256);
  const auto settle=[&](plugin::PresetManager& m){for(int i=0;i<400&&(i<8||!m.acceptsPaddedEdit());++i)m.process(l.data(),r.data(),256);return m.acceptsPaddedEdit();};
  CHECK(old.saveAB(1));
  auto next=old.state();next.bands[0]->frequency=3000;CHECK(old.commitLivePadded(next)&&settle(old));
  auto candidate=old.snapshot();fitStructural(candidate,Structural{});
  CHECK(latencyBudget(fs,candidate)==0&&!candidate.bands[0]->brickwall);
  CHECK(old.commitLivePadded(candidate)&&settle(old));
  plugin::PresetManager rebuilt(fs,candidate,latencyBudget(fs,candidate));
  old.handOver(rebuilt);
  CHECK(rebuilt.undoLivePadded()&&rebuilt.state().bands[0]->frequency==3000&&rebuilt.state().bands[0]->brickwall&&rebuilt.state().advanced.linearPhaseTaps==2047&&settle(rebuilt));
  CHECK(!rebuilt.running().bands[0]->brickwall&&!rebuilt.running().advanced.linearPhaseTaps);
  CHECK(rebuilt.undoLivePadded()&&rebuilt.state().bands[0]->frequency==2000&&rebuilt.state().bands[0]->brickwall&&settle(rebuilt));
  CHECK(rebuilt.redoLivePadded()&&rebuilt.state().bands[0]->frequency==3000&&settle(rebuilt));
  CHECK(rebuilt.recallLivePaddedAB(1)&&rebuilt.state().bands[0]->frequency==2000&&rebuilt.latency()==0);
  CHECK(!old.state().bands[0]->brickwall&&old.undoLivePadded()&&old.state().bands[0]->brickwall);   // a withdrawn offer leaves the old manager as it was
 }
 return 0;
}

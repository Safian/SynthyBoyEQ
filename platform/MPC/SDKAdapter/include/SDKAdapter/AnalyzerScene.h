#pragma once
#include <EQEngine/AnalyzerWorker.h>
#include <SpectrumDisplay/SpectrumDisplay.h>
#include <array>
#include <RTAAnalyzer/RTAAnalyzer.h>
#include <Goniometer/Goniometer.h>
#include <StereoAnalyzer/StereoAnalyzer.h>
#include <WaterfallAnalyzer/WaterfallAnalyzer.h>
#include <memory>
#include <functional>
#include <SDKAdapter/MatchWorkflow.h>
#include <SDKAdapter/DisplayTelemetry.h>
#include <SDKAdapter/PrepareGuard.h>
#include <SDKAdapter/StudioColors.h>
namespace synthyboy::mpc {
// Single non-audio owner. Consume each packet once and feed both FFT streams.
// The overlay controller must render on this owner, or use a separate snapshot.
enum class AnalyzerMode {Spectrum,RTA,Spectrogram,Waterfall,Goniometer,StereoFrequency,Waveform};
struct AnalyzerSettings {
 static constexpr unsigned hopSamples=512;
 unsigned hop()const noexcept{return fftSize>=8192?1024:hopSamples;}
 unsigned historyStride()const noexcept{
  return std::isfinite(speed)&&speed>0?unsigned(std::clamp(std::round(1./speed),1.,8.)):1;
 }
 double historyRowSeconds(double fs)const noexcept{
  return historyStride()*hop()/std::max(1.,fs);
 }
 unsigned source=0, bandsPerOctave=3, palette=0, fftSize=2048, rtaWeighting=0, compare=0;   // rtaWeighting: Flat / A / C (display only); compare: Off / Reference / Difference
 double rtaAverageMs=80;
 dsp::WindowFunction window=dsp::WindowFunction::Hann;
 double smoothing=80, tilt=0, range=96, speed=1, decay=12, angle=.4;
 bool freeze=false,peakHold=false;
 bool operator==(const AnalyzerSettings& o)const noexcept{
  return window==o.window&&fftSize==o.fftSize&&source==o.source&&bandsPerOctave==o.bandsPerOctave&&palette==o.palette&&smoothing==o.smoothing&&tilt==o.tilt&&range==o.range&&speed==o.speed&&decay==o.decay&&angle==o.angle&&freeze==o.freeze&&peakHold==o.peakHold&&rtaWeighting==o.rtaWeighting&&compare==o.compare&&rtaAverageMs==o.rtaAverageMs;
 }
};
struct AnalyzerFrame {
 std::array<double,4097> pre{},post{};
 double fs=0;
 std::uint64_t sequence=0;
 bool valid=false;
 std::size_t bins=1025;
 AnalyzerMode mode=AnalyzerMode::Spectrum;
 AnalyzerSettings settings{};
 std::array<double,4097> prePeak{},postPeak{};
 std::array<float,128> rta{};
 unsigned rtaCount=0;
 // Goniometer: every fourth post-EQ sample of the last 4096. Waveform: minimum and maximum of L and R per 128-sample packet (1.5 s at 44.1 kHz).
 static constexpr unsigned scopePoints=1024,scopeDecimation=4,waveColumns=512,historyRows=192,historyBands=64,waterfallStep=8,widthPoints=128;
 std::array<dsp::GoniometerPoint,scopePoints> scope{};
 struct WaveColumn {float minL=0,maxL=0,minR=0,maxR=0;};
 std::array<WaveColumn,waveColumns> wave{};
 unsigned scopeCount=0,scopeWrite=0,waveCount=0,waveWrite=0;
 float scopePeak=0;   // largest |L+R|/2 or |L-R|/2, falling slowly: the goniometer enlarges quiet signals by it
 float scopeZoom()const noexcept{return std::clamp(.9f/std::max(scopePeak,1e-6f),1.f,16.f);}
 std::array<double,4097> sideDb{},midDb{};
 // Side to mid amplitude per frequency in percent, 20 Hz to 20 kHz in even log steps. Negative: no signal there, so no width either.
 static constexpr double widthFloorDb=-90,widthMax=200;
 std::array<float,widthPoints> width{};
 std::array<std::array<float,historyBands>,historyRows> history{};   // newest row first
 std::array<std::array<float,historyBands>,historyRows/waterfallStep> waterfall{};   // every eighth row, newest first, less the decay of its age
 unsigned historyCount=0;
 unsigned waterfallCount()const noexcept{return (historyCount+waterfallStep-1)/waterfallStep;}
 DisplayTelemetry display{};
 MatchStatus matchStatus=MatchStatus::Idle;
 unsigned matchSourceFrames=0,matchReferenceFrames=0,matchBands=0;
 std::array<float,64> cmpFreq{},cmpSource{},cmpReference{};unsigned cmpCount=0;   // the EQ Match captures (source and reference mean levels on the capture grid), for the compare overlay
 double matchInitialRms=0,matchFinalRms=0;
 template<class Scene> bool emit(Scene& scene,mpcui::PlotRect rect,std::size_t limit)const {
  if(!valid)return false;
  std::array<float,256> rows{};
  const auto count=std::min(rows.size(),limit);
  const auto high=std::min(20000.,fs*.5);
  const mpcui::PlotRange range{6-settings.range,6};
  auto draw=[&](const auto& data,uint32_t color,uint32_t fill=0){return mpcui::emitSpectrum(scene,data.data(),bins,fs,20,high,rect,range,{color,fill,1.f,fill!=0,range.bottomDb},count,rows.data(),rows.size(),limit);};
  if(settings.source!=2&&!draw(pre,studio::caption,studio::alpha(studio::caption, 30)))return false;
  if(settings.source!=1&&!draw(post,studio::mint,studio::alpha(studio::mint, 85)))return false;
  if(settings.peakHold){
   if(settings.source!=2&&!draw(prePeak,studio::alpha(studio::caption, 136)))return false;
   if(settings.source!=1&&!draw(postPeak,studio::alpha(studio::mint, 136)))return false;
  }
  return !scene.overflow;
 }
};
// Standard A and C weighting (IEC 61672) in dB; display only, the engine measures flat.
inline double weightingDb(unsigned kind,double hz) noexcept {
 if(kind==0||hz<=0)return 0;
 const double f2=hz*hz,c1=20.6*20.6,c4=12194.*12194.;
 if(kind==1){const double ra=c4*f2*f2/((f2+c1)*std::sqrt((f2+107.7*107.7)*(f2+737.9*737.9))*(f2+c4));return 20*std::log10(ra)+2.0;}
 const double rc=c4*f2/((f2+c1)*(f2+c4));return 20*std::log10(rc)+.06;
}
class AnalyzerScene {
 // Both channels of one signal: one transform per frame, one smoothed spectrum per channel.
 struct Signal {
  dsp::SpectrumPairStream stream;dsp::SpectrumDisplayState display;
  Signal(const AnalyzerSettings& s):stream(s.fftSize,s.hop(),s.window),display(s.fftSize/2+1,2){}
  void reset()noexcept{stream.reset();display.reset();}
 };
 using RTAPair=std::array<std::unique_ptr<dsp::RTAAnalyzer>,2>;
 unsigned fft_=2048;
 std::unique_ptr<Signal> pre_,post_;
 std::array<double,4097> powerL_{},powerR_{};   // scratch of one frame
 RTAPair rta_;
 std::unique_ptr<dsp::StereoAnalyzer> stereo_;
 std::array<dsp::StereoBin,4097> stereoBins_{};
 dsp::SpectrogramAnalyzer history_{AnalyzerFrame::historyBands,AnalyzerFrame::historyRows};
 AnalyzerFrame extra_{};
 std::uint64_t expected_=0,epoch_=0;
 bool seen_=false;
 AnalyzerSettings settings_{};
 MatchWorkflow match_;
 DisplayTelemetry display_{};std::function<void(const plugin::AnalyzerPacket&)> tap_;

 unsigned historyTick_=0;

 double fs_=0;
 bool ready_=false;
 std::uint64_t frame_=0;
 double highHz()const noexcept{return std::min(20000.,fs_*.5);}
 double hopMs()const noexcept{return 1000.*settings_.hop()/fs_;}
 static RTAPair makeRta(const AnalyzerSettings& s,double fs){
  RTAPair p;for(auto& r:p)r=std::make_unique<dsp::RTAAnalyzer>(s.fftSize,fs,s.bandsPerOctave,20,std::min(20000.,fs*.5));
  return p;
 }
 using Bins=const std::complex<double>*;
 template<class Scale> void scaled(Bins left,Bins right,std::size_t bins,Scale scale)noexcept{
  for(std::size_t k=0;k<bins;++k){const double x=scale(k);powerL_[k]=std::norm(left[k])*x;powerR_[k]=std::norm(right[k])*x;}
 }
 void show(Signal& s,Bins left,Bins right,std::size_t bins)noexcept{
  scaled(left,right,bins,[&](std::size_t k){const double a=s.stream.analyzer().amplitudeScale(k);return a*a;});
  s.display.updatePair(powerL_.data(),powerR_.data(),bins,hopMs(),settings_.smoothing);
 }
 void showBands(Bins left,Bins right,std::size_t bins)noexcept{
  scaled(left,right,bins,[&](std::size_t k){return post_->stream.analyzer().powerScale(k);});
  if(!rta_[0]->update(powerL_.data(),bins,hopMs(),settings_.rtaAverageMs)||!rta_[1]->update(powerR_.data(),bins,hopMs(),settings_.rtaAverageMs))return;
  extra_.rtaCount=unsigned(std::min<std::size_t>(extra_.rta.size(),rta_[0]->bands()));
  for(unsigned i=0;i<extra_.rtaCount;++i)extra_.rta[i]=float(dsp::rtaLevelDb(std::max(rta_[0]->meanSquare()[i],rta_[1]->meanSquare()[i]))+weightingDb(settings_.rtaWeighting,rta_[0]->band(i).centerHz));
 }
 // Mid and Side read on the scale of the Spectrum view: the peak level of a sine.
 double stereoOffsetDb()const noexcept{return post_->stream.analyzer().sineOffsetDb();}
 void showStereo(Bins left,Bins right,std::size_t bins)noexcept{
  if(!stereo_->analyzeSpectra(left,right,stereoBins_.data(),bins,hopMs(),80))return;
  const double offset=stereoOffsetDb();
  const dsp::LogPoints axis(bins,fs_,20,highHz(),AnalyzerFrame::widthPoints);
  for(std::size_t i=0;i<axis.size();++i){
   const double mid=axis.sum(i,[&](std::size_t k){return stereoBins_[k].midPower;}),side=axis.sum(i,[&](std::size_t k){return stereoBins_[k].sidePower;});
   extra_.width[i]=dsp::powerToDb(mid+side)+offset<AnalyzerFrame::widthFloorDb?-1.f:float(std::min(AnalyzerFrame::widthMax,100*std::sqrt(side/std::max(mid,1e-30))));
  }
 }
 void addHistoryRow(std::size_t bins,std::uint64_t end)noexcept{
  std::array<double,AnalyzerFrame::historyBands> row{};
  const dsp::LogPoints axis(bins,fs_,20,highHz(),row.size());
  for(std::size_t i=0;i<row.size();++i)row[i]=std::sqrt(axis.peak(i,[&](std::size_t k){return post_->display.power(k);}));
  history_.push(row.data(),row.size(),end);
 }
public:
 // Construct complete replacement before committing; all calls are on the
 // stopped/analysis owner, never the audio callback.
 bool rebuild(double fs,const AnalyzerSettings& s){
  if(static_cast<unsigned>(s.window)>3||!std::isfinite(fs)||fs<=40||(s.fftSize!=1024&&s.fftSize!=2048&&s.fftSize!=4096&&s.fftSize!=8192))return false;
  try {
   if(!std::isfinite(s.smoothing)||s.smoothing<0)return false;
   auto pre=std::make_unique<Signal>(s),post=std::make_unique<Signal>(s);
   auto rta=makeRta(s,fs);
   auto stereo=std::make_unique<dsp::StereoAnalyzer>(s.fftSize,s.window);
   pre_=std::move(pre);post_=std::move(post);rta_=std::move(rta);stereo_=std::move(stereo);
   fft_=s.fftSize;fs_=fs;settings_=s;reset();return true;
  }catch(...){return false;}
 }
 bool configure(double fs){resetInPlace(display_);return rebuild(fs,settings_)&&match_.configure(fs);}
 DisplayTelemetry& displayTelemetry()noexcept{return display_;}
 MatchWorkflow& match()noexcept{return match_;}
 void resetMatch()noexcept{match_.clear();}
 void matchCapture(bool source,bool reference,unsigned input)noexcept{match_.input(input);match_.capture(source,reference);}
 void reset() noexcept {
  for(auto* s:{pre_.get(),post_.get()})if(s){s->reset();s->display.peakHold(settings_.peakHold);}
  for(auto& r:rta_)if(r)r->reset();
  if(stereo_)stereo_->reset();
  history_.clear();seen_=false;resetInPlace(extra_);historyTick_=0;ready_=false;frame_=0;
 }
 bool settings(const AnalyzerSettings& s){
  if(s==settings_)return false;
  if(s.fftSize!=fft_||s.window!=settings_.window)return rebuild(fs_,s);
  if(!pre_||!post_||!std::isfinite(s.smoothing)||s.smoothing<0)return false;
  if(s.bandsPerOctave!=settings_.bandsPerOctave&&fs_>40){
   try{rta_=makeRta(s,fs_);}catch(...){return false;}
  }
  const bool unfreeze=settings_.freeze&&!s.freeze;
  // History is a uniform grid. Do not reinterpret older rows at a new cadence.
  if(settings_.historyStride()!=s.historyStride()){historyTick_=0;history_.clear();}
  settings_=s;
  if(unfreeze){reset();}
  pre_->display.peakHold(s.peakHold);post_->display.peakHold(s.peakHold);
  return true;
 }
 bool ready()const noexcept{return ready_;}
 std::optional<dsp::SpectrumPeak> findPeakNear(double targetHz,double maxOctaves=0.35,double minimumDb=-80.)const noexcept{
  const auto* sig=settings_.source==1?pre_.get():post_.get();
  if(!sig||!ready_||!(fs_>0))return {};
  return sig->display.findPeakNear(targetHz,fs_,maxOctaves,minimumDb);
 }
 // Control thread: an extra consumer of every drained packet (the auto gain measurement).
 void packetTap(std::function<void(const plugin::AnalyzerPacket&)> tap){tap_=std::move(tap);}
 std::uint64_t frame()const noexcept{return frame_;}
 template<class Source> std::size_t drain(Source& source,std::size_t budget){
  if(!pre_||!post_)return 0;
  plugin::AnalyzerPacket p;std::size_t n=0;
  while(n<budget&&source.pollAnalyzer(p)){
   ++n;if(tap_)tap_(p);display_.packet(p,fs_);
   match_.consume(p);
   if(settings_.freeze)continue;
   if(seen_&&(p.firstSample!=expected_||p.timelineEpoch!=epoch_))reset();
   seen_=true;expected_=p.firstSample+p.frames;epoch_=p.timelineEpoch;
   {
    AnalyzerFrame::WaveColumn column{p.postL[0],p.postL[0],p.postR[0],p.postR[0]};
    extra_.scopePeak*=float(std::exp(-double(p.frames)/fs_));   // 1 s time constant
    for(unsigned i=0;i<p.frames;++i){
     const float l=p.postL[i],r=p.postR[i];
     column={std::min(column.minL,l),std::max(column.maxL,l),std::min(column.minR,r),std::max(column.maxR,r)};
     const auto point=dsp::goniometerPoint(l,r);
     extra_.scopePeak=std::max({extra_.scopePeak,std::abs(point.x),std::abs(point.y)});
     if(i%AnalyzerFrame::scopeDecimation)continue;
     extra_.scope[extra_.scopeWrite]=point;extra_.scopeWrite=(extra_.scopeWrite+1)%AnalyzerFrame::scopePoints;extra_.scopeCount=std::min(extra_.scopeCount+1,AnalyzerFrame::scopePoints);
    }
    extra_.wave[extra_.waveWrite]=column;extra_.waveWrite=(extra_.waveWrite+1)%AnalyzerFrame::waveColumns;extra_.waveCount=std::min(extra_.waveCount+1,AnalyzerFrame::waveColumns);
   }
   // Both streams have the same size and hop and see the same packets, so their frames end together.
   const bool ok=pre_->stream.push(p.preL.data(),p.preR.data(),p.frames,p.firstSample,[&](std::uint64_t,Bins left,Bins right,std::size_t bins){show(*pre_,left,right,bins);})
    &&post_->stream.push(p.postL.data(),p.postR.data(),p.frames,p.firstSample,[&](std::uint64_t end,Bins left,Bins right,std::size_t bins){
     show(*post_,left,right,bins);showBands(left,right,bins);showStereo(left,right,bins);
     ready_=true;frame_=end;
     if(++historyTick_>=settings_.historyStride()){historyTick_=0;addHistoryRow(bins,end);}
    });
   if(!ok)reset();
  }
  return n;
 }
 // Fills `f` in place (every field is overwritten); the destination is a mailbox slot or heap object: an AnalyzerFrame is 420 KB and never lives on a stack.
 void snapshotInto(AnalyzerFrame& f)const noexcept{f=extra_;f.fs=fs_;f.sequence=frame_;f.valid=ready_;f.settings=settings_;f.bins=fft_/2+1;
 if(ready_){
 const double offset=stereoOffsetDb();
 for(std::size_t i=0;i<f.bins;++i){f.midDb[i]=dsp::powerToDb(stereoBins_[i].midPower)+offset;f.sideDb[i]=dsp::powerToDb(stereoBins_[i].sidePower)+offset;}pre_->display.copyDb(f.pre.data(),f.pre.size(),fs_,settings_.tilt);post_->display.copyDb(f.post.data(),f.post.size(),fs_,settings_.tilt);
 if(settings_.peakHold){pre_->display.copyDb(f.prePeak.data(),f.prePeak.size(),fs_,settings_.tilt,true);post_->display.copyDb(f.postPeak.data(),f.postPeak.size(),fs_,settings_.tilt,true);}}
 f.historyCount=unsigned(history_.frames());
 std::uint64_t end=0,newest=0;
 for(unsigned age=0;age<f.historyCount;++age){history_.copyFrame(age,f.history[age].data(),f.history[age].size(),end);if(!age)newest=end;}
 dsp::WaterfallSlice slice;
 for(unsigned i=0;i<f.waterfallCount();++i)dsp::waterfallSlice(history_,i*AnalyzerFrame::waterfallStep,newest,fs_,settings_.decay,f.waterfall[i].data(),f.waterfall[i].size(),slice);
 f.display=display_;
 f.matchStatus=match_.status();f.matchSourceFrames=static_cast<unsigned>(std::min<std::size_t>(match_.sourceFrames(),UINT32_MAX));f.matchReferenceFrames=static_cast<unsigned>(std::min<std::size_t>(match_.referenceFrames(),UINT32_MAX));
 if(match_.result()){f.matchBands=match_.result()->bands.size();f.matchInitialRms=match_.result()->initialRms;f.matchFinalRms=match_.result()->finalRms;}
 if(const auto points=match_.points()){
  f.cmpCount=unsigned(std::min<std::size_t>(points->size(),f.cmpFreq.size()));
  for(unsigned i=0;i<f.cmpCount;++i){f.cmpFreq[i]=float((*points)[i].frequency);f.cmpSource[i]=float((*points)[i].sourceDb);f.cmpReference[i]=float((*points)[i].referenceDb);}
 }
 }
 // Test / tool convenience only (returns the 420 KB frame by value): the plugin uses snapshotInto.
 AnalyzerFrame snapshot()const{AnalyzerFrame f;snapshotInto(f);return f;}
 template<class Scene> bool emit(Scene& scene,mpcui::PlotRect rect,std::size_t backendLimit){auto f=std::make_unique<AnalyzerFrame>();snapshotInto(*f);return f->emit(scene,rect,backendLimit);}
};
}

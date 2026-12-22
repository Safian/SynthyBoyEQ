#pragma once
#include <EQEngine/AnalyzerWorker.h>
#include <SpectrumDisplay/SpectrumDisplay.h>
#include <array>
#include <RTAAnalyzer/RTAAnalyzer.h>
#include <StereoAnalyzer/StereoAnalyzer.h>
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
 unsigned historyStride()const noexcept{
  return std::isfinite(speed)&&speed>0?unsigned(std::clamp(std::round(1./speed),1.,8.)):1;
 }
 double historyRowSeconds(double fs)const noexcept{
  return historyStride()*hopSamples/std::max(1.,fs);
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
 std::array<float,128> left{},right{};
 std::array<double,4097> sideDb{},midDb{};
 std::array<std::array<float,64>,32> history{};
 unsigned historyCount=0,historyWrite=0;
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
 unsigned fft_=2048;
 std::unique_ptr<plugin::AnalyzerWorker> pre_,post_;
 std::array<double,4097> preDb_{},postDb_{};
 std::unique_ptr<dsp::RTAAnalyzer> rta_;
 std::unique_ptr<dsp::StereoAnalyzer> stereo_;
 std::array<dsp::StereoBin,4097> stereoBins_{};
 std::array<float,8192> stereoL_{},stereoR_{},orderedL_{},orderedR_{};
 unsigned stereoWrite_=0,stereoFilled_=0;
 AnalyzerFrame extra_{};
 std::uint64_t expected_=0,epoch_=0;
 bool seen_=false;
 AnalyzerSettings settings_{};
 MatchWorkflow match_;
 DisplayTelemetry display_{};std::function<void(const plugin::AnalyzerPacket&)> tap_;
 // Independent fixed-window capture workers keep EQ Match independent of display FFT settings.
 plugin::AnalyzerWorker matchSource_{2048,1024,plugin::AnalyzerSource::PreLeft};
 plugin::AnalyzerWorker matchReference_{2048,1024,plugin::AnalyzerSource::PreLeft};
 unsigned matchInput_=0;
 unsigned historyTick_=0;

 double fs_=0;
 bool ready_=false;
 std::uint64_t frame_=0;
public:
 // Construct complete replacement before committing; all calls are on the
 // stopped/analysis owner, never the audio callback.
 bool rebuild(double fs,const AnalyzerSettings& s){
  if(static_cast<unsigned>(s.window)>3||!std::isfinite(fs)||fs<=40||(s.fftSize!=1024&&s.fftSize!=2048&&s.fftSize!=4096&&s.fftSize!=8192))return false;
  try {
   auto pre=std::make_unique<plugin::AnalyzerWorker>(s.fftSize,AnalyzerSettings::hopSamples,plugin::AnalyzerSource::PreLeft,s.window);
   auto post=std::make_unique<plugin::AnalyzerWorker>(s.fftSize,AnalyzerSettings::hopSamples,plugin::AnalyzerSource::PostLeft,s.window);
   auto rta=std::make_unique<dsp::RTAAnalyzer>(s.fftSize,fs,s.bandsPerOctave,20,std::min(20000.,fs*.5));
   auto stereo=std::make_unique<dsp::StereoAnalyzer>(s.fftSize,s.window);
   if(!pre->configureDisplay(fs,s.smoothing)||!post->configureDisplay(fs,s.smoothing))return false;
   pre_=std::move(pre);post_=std::move(post);rta_=std::move(rta);stereo_=std::move(stereo);
   fft_=s.fftSize;fs_=fs;settings_=s;reset();return true;
  }catch(...){return false;}
 }
 bool configure(double fs){resetInPlace(display_);return rebuild(fs,settings_)&&match_.configure(fs);}
 DisplayTelemetry& displayTelemetry()noexcept{return display_;}
 MatchWorkflow& match()noexcept{return match_;}
 void resetMatch()noexcept{match_.clear();matchSource_.reset();matchReference_.reset();}
 void matchCapture(bool source,bool reference,unsigned input)noexcept{
  if(input!=matchInput_){matchInput_=input;matchReference_.select(input==1?plugin::AnalyzerSource::PostLeft:input==2?plugin::AnalyzerSource::PreRight:plugin::AnalyzerSource::PreLeft);}
  match_.capture(source,reference);
 }
 void reset() noexcept {
  if(pre_){pre_->reset();pre_->setSmoothing(settings_.smoothing);pre_->display().peakHold(settings_.peakHold);}
  if(post_){post_->reset();post_->setSmoothing(settings_.smoothing);post_->display().peakHold(settings_.peakHold);}
  if(rta_)rta_->reset();if(stereo_)stereo_->reset();
  stereoWrite_=stereoFilled_=0;seen_=false;resetInPlace(extra_);historyTick_=0;ready_=false;frame_=0;
 }
 bool settings(const AnalyzerSettings& s){
  if(s==settings_)return false;
  if(s.fftSize!=fft_||s.window!=settings_.window)return rebuild(fs_,s);
  if(!pre_||!post_)return false;
  if(s.bandsPerOctave!=settings_.bandsPerOctave&&fs_>40){
   try{rta_=std::make_unique<dsp::RTAAnalyzer>(fft_,fs_,s.bandsPerOctave,20,std::min(20000.,fs_*.5));}catch(...){return false;}
  }
  const bool unfreeze=settings_.freeze&&!s.freeze;
  // History is a uniform grid. Do not reinterpret older rows at a new cadence.
  if(settings_.historyStride()!=s.historyStride())historyTick_=extra_.historyCount=extra_.historyWrite=0;
  settings_=s;
  if(unfreeze){reset();}
  pre_->setSmoothing(s.smoothing);post_->setSmoothing(s.smoothing);
  pre_->display().peakHold(s.peakHold);post_->display().peakHold(s.peakHold);
  return true;
 }
 bool ready()const noexcept{return ready_;}
 // Control thread: an extra consumer of every drained packet (the auto gain measurement).
 void packetTap(std::function<void(const plugin::AnalyzerPacket&)> tap){tap_=std::move(tap);}
 std::uint64_t frame()const noexcept{return frame_;}
 template<class Source> std::size_t drain(Source& source,std::size_t budget){
  if(!pre_||!post_)return 0;
  plugin::AnalyzerPacket p;std::size_t n=0;
  while(n<budget&&source.pollAnalyzer(p)){
   ++n;if(tap_)tap_(p);display_.packet(p);
   if(match_.capturing()){
    matchSource_.consume(p,[&](auto,const double* amp,const double*,auto bins){match_.feed(false,amp,bins);});
    matchReference_.consume(p,[&](auto,const double* amp,const double*,auto bins){match_.feed(true,amp,bins);});
   }else{matchSource_.reset();matchReference_.reset();}
   if(settings_.freeze)continue;
   if(seen_&&(p.firstSample!=expected_||p.timelineEpoch!=epoch_))reset();
   seen_=true;expected_=p.firstSample+p.frames;epoch_=p.timelineEpoch;
   extra_.left=p.postL;extra_.right=p.postR;
   for(unsigned i=0;i<p.frames;++i){stereoL_[stereoWrite_]=p.postL[i];stereoR_[stereoWrite_]=p.postR[i];++stereoWrite_;stereoFilled_=std::min<unsigned>(fft_,stereoFilled_+1);stereoWrite_%=fft_;}
   std::uint64_t a=0,b=0;
   bool first=pre_->consume(p,[&](auto end,const double*,const double*,auto){a=end;});
   bool second=post_->consume(p,[&](auto end,const double*,const double* power,auto bins){b=end;if(rta_&&rta_->update(power,bins,512000./fs_,settings_.rtaAverageMs)){extra_.rtaCount=std::min<std::size_t>(extra_.rta.size(),rta_->bands());for(unsigned i=0;i<extra_.rtaCount;++i)extra_.rta[i]=float(dsp::powerToDb(rta_->meanSquare()[i])+weightingDb(settings_.rtaWeighting,rta_->band(i).centerHz));}});
   if(!first||!second){reset();continue;}
   if(a&&a==b){
    ready_=pre_->display().copyDb(preDb_.data(),preDb_.size(),fs_)&&post_->display().copyDb(postDb_.data(),postDb_.size(),fs_);
    if(ready_){
     frame_=a;
     if(stereoFilled_==fft_){
      for(unsigned i=0;i<fft_;++i){orderedL_[i]=stereoL_[(stereoWrite_+i)%fft_];orderedR_[i]=stereoR_[(stereoWrite_+i)%fft_];}
      if(stereo_->analyze(orderedL_.data(),orderedR_.data(),fft_,stereoBins_.data(),fft_/2+1,512000./fs_,80)){
      for(unsigned i=0;i<fft_/2+1;++i){extra_.midDb[i]=dsp::powerToDb(stereoBins_[i].midPower);extra_.sideDb[i]=dsp::powerToDb(stereoBins_[i].sidePower);}
     }
     }
     if(++historyTick_>=settings_.historyStride()){
     historyTick_=0;
     auto& row=extra_.history[extra_.historyWrite];
     for(unsigned i=0;i<row.size();++i){const double f=20*std::pow(std::min(20000.,fs_*.5)/20,i/double(row.size()-1));const auto bin=std::min<std::size_t>(fft_/2,std::lround(f*fft_/fs_));row[i]=postDb_[bin];}
     extra_.historyWrite=(extra_.historyWrite+1)%extra_.history.size();extra_.historyCount=std::min<unsigned>(extra_.historyCount+1,extra_.history.size());
     }
    }
   }
  }
  return n;
 }
 // Fills `f` in place (every field is overwritten); the destination is a mailbox slot or heap object: an AnalyzerFrame is 364 KB and never lives on a stack.
 void snapshotInto(AnalyzerFrame& f)const noexcept{f=extra_;f.pre=preDb_;f.post=postDb_;f.fs=fs_;f.sequence=frame_;f.valid=ready_;f.settings=settings_;f.bins=fft_/2+1;
 if(ready_){pre_->display().copyDb(f.pre.data(),f.pre.size(),fs_,settings_.tilt);post_->display().copyDb(f.post.data(),f.post.size(),fs_,settings_.tilt);
 if(settings_.peakHold){pre_->display().copyDb(f.prePeak.data(),f.prePeak.size(),fs_,settings_.tilt,true);post_->display().copyDb(f.postPeak.data(),f.postPeak.size(),fs_,settings_.tilt,true);}}
 f.display=display_;
 f.matchStatus=match_.status();f.matchSourceFrames=static_cast<unsigned>(std::min<std::size_t>(match_.sourceFrames(),UINT32_MAX));f.matchReferenceFrames=static_cast<unsigned>(std::min<std::size_t>(match_.referenceFrames(),UINT32_MAX));
 if(match_.result()){f.matchBands=match_.result()->bands.size();f.matchInitialRms=match_.result()->initialRms;f.matchFinalRms=match_.result()->finalRms;}
 if(const auto points=match_.points()){
  f.cmpCount=unsigned(std::min<std::size_t>(points->size(),f.cmpFreq.size()));
  for(unsigned i=0;i<f.cmpCount;++i){f.cmpFreq[i]=float((*points)[i].frequency);f.cmpSource[i]=float((*points)[i].sourceDb);f.cmpReference[i]=float((*points)[i].referenceDb);}
 }
 }
 // Test / tool convenience only (returns the 364 KB frame by value): the plugin uses snapshotInto.
 AnalyzerFrame snapshot()const{AnalyzerFrame f;snapshotInto(f);return f;}
 template<class Scene> bool emit(Scene& scene,mpcui::PlotRect rect,std::size_t backendLimit){auto f=std::make_unique<AnalyzerFrame>();snapshotInto(*f);return f->emit(scene,rect,backendLimit);}
};
}

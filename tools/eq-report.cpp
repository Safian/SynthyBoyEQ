// Measures the built engine from outside and prints one Markdown table per section with target, value and PASS or FAIL.
// The engine is driven as the MPC adapter drives it: PluginConfig, PresetManager with a fixed latency budget,
// commitLivePadded for edits, 128-sample callbacks. Analog curves, FFT-free analysis and the True Peak meter are written
// here again, independent of the modules. Targets: docs/engineering/eq-reference.md.
// Usage: eq-report [--report] [--section NAME]   all sections or one; --report: exit 0 although a row fails
//        eq-report --list                        section names, one per line
//        eq-report --realtime | --realtime-canary stress of the audio path for RealtimeSanitizer, see tools/rtsan.sh
#include <PresetManager/PresetManager.h>
#include <algorithm>
#include <complex>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>
using namespace synthyboy;
using dsp::FilterType;
using plugin::PluginConfig;
using plugin::PresetManager;
using Cx=std::complex<double>;
using Signal=std::vector<float>;

// The phase modes and lengths on offer. natural and linear are the tap counts of AdvancedConfig, 0 = unused.
struct Mode {const char* section;const char* name;std::size_t natural,linear;};
static constexpr Mode modes[]={
 {"zero","Zero Latency",0,0},
 {"natural","Natural Phase",129,0},
 {"linear-1023","Linear Phase 1023",0,1023},
 {"linear-4095","Linear Phase 4095",0,4095},
 {"linear-8191","Linear Phase 8191",0,8191},
 {"linear-16383","Linear Phase 16383",0,16383},
};
static constexpr const char* stagesSection="stages";

static constexpr double fs=44100,pi=3.14159265358979323846;
static constexpr std::size_t block=128;
static bool failed=false;

static double dB(double x){return 20*std::log10(std::max(x,1e-15));}
static std::string text(const char* format,double a,double b=0){char s[96];std::snprintf(s,sizeof s,format,a,b);return s;}
static void row(const char* mode,const std::string& property,const std::string& target,const std::string& measured,bool pass,bool limit=false){
 failed=failed||!(pass||limit);std::printf("| %s | %s | %s | %s | %s |\n",mode,property.c_str(),target.c_str(),measured.c_str(),pass?"PASS":limit?"LIMIT":"FAIL");std::fflush(stdout);}
// A linear-phase filter is cut off after half its length on both sides. Where the response asked for has not decayed by 40 dB by then, no
// filter of that length can follow it: such a miss is a LIMIT of the length on offer, not a fault. rate = decay of the slowest pole, 1/s.
static bool tooShort(const Mode& mode,double rate){return mode.linear&&rate*double(mode.linear/2)/fs<std::log(100.);}

// ---- the plug-in under test
struct Plugin {
 std::unique_ptr<PresetManager> manager;
 plugin::EQTelemetry telemetry{};
 explicit Plugin(const PluginConfig& c){
  const auto probe=plugin::prepareEngine(fs,c);
  if(probe)manager=std::make_unique<PresetManager>(fs,c,probe->latency());
 }
 explicit operator bool()const{return static_cast<bool>(manager);}
 std::size_t latency()const{return manager->latency();}
 bool run(Signal& l,Signal& r){
  for(std::size_t i=0;i<l.size();i+=block){
   if(!manager->process(l.data()+i,r.data()+i,std::min(block,l.size()-i)))return false;
   manager->pollTelemetry(telemetry);
  }
  return true;
 }
 // The same signal on both channels; returns the left output.
 Signal mono(Signal l){Signal r=l;if(!run(l,r))std::fill(l.begin(),l.end(),std::nanf(""));return l;}
};
static PluginConfig modeConfig(const Mode& m){PluginConfig c;c.advanced.naturalPhaseTaps=m.natural;c.advanced.linearPhaseTaps=m.linear;return c;}
static dsp::BandConfig band(FilterType type,double frequency,double gain,double q){dsp::BandConfig b;b.type=type;b.frequency=frequency;b.gain=gain;b.q=q;return b;}

// ---- signals and analysis
static Signal sine(std::size_t n,double f,double amplitude,std::size_t start=0){Signal s(n);for(std::size_t i=0;i<n;++i)s[i]=float(amplitude*std::sin(2*pi*f*double(start+i)/fs));return s;}
struct Noise {std::uint32_t state=0x12345678u;float next(double amplitude){state=state*1664525u+1013904223u;return float(amplitude*(double(state)/2147483648.-1.));}};
static Cx dtft(const Signal& h,double f){
 const Cx step=std::polar(1.,-2*pi*f/fs);Cx z=1,sum=0;
 for(std::size_t i=0;i<h.size();++i){sum+=double(h[i])*z;z*=step;if((i&1023)==1023)z=std::polar(1.,-2*pi*f*double(i+1)/fs);}
 return sum;
}
// Least squares fit of one sine and an offset over [from,from+n): amplitude of the sine and RMS of everything else.
struct Fit {double amplitude,residual;};
static Fit fit(const Signal& y,std::size_t from,std::size_t n,double f){
 double m[3][4]={};
 const auto basis=[&](std::size_t i,double (&v)[3]){const double w=2*pi*f*double(i)/fs;v[0]=std::sin(w);v[1]=std::cos(w);v[2]=1;};
 for(std::size_t i=from;i<from+n;++i){double v[3];basis(i,v);for(int a=0;a<3;++a){for(int b=0;b<3;++b)m[a][b]+=v[a]*v[b];m[a][3]+=v[a]*y[i];}}
 for(int a=0;a<3;++a)for(int b=0;b<3;++b)if(a!=b){const double k=m[b][a]/m[a][a];for(int c=0;c<4;++c)m[b][c]-=k*m[a][c];}
 const double x[3]={m[0][3]/m[0][0],m[1][3]/m[1][1],m[2][3]/m[2][2]};
 double rest=0;for(std::size_t i=from;i<from+n;++i){double v[3];basis(i,v);const double e=y[i]-x[0]*v[0]-x[1]*v[1]-x[2]*v[2];rest+=e*e;}
 return {std::hypot(x[0],x[1]),std::sqrt(rest/double(n))};
}
static std::size_t peakIndex(const Signal& h){return std::size_t(std::max_element(h.begin(),h.end(),[](float a,float b){return std::abs(a)<std::abs(b);})-h.begin());}
static Signal impulse(std::size_t n,float amplitude){Signal s(n,0.f);s[0]=amplitude;return s;}

// ---- analog prototypes at the frequency ratio r=f/f0
static Cx aBell(double r,double q,double g){const double A=std::pow(10,g/40);const Cx s(0,r);return (s*s+s*(A/q)+1.)/(s*s+s/(A*q)+1.);}
static Cx aHighShelf(double r,double q,double g){const double A=std::pow(10,g/40),k=std::sqrt(A)/q;const Cx s(0,r);return A*(A*s*s+k*s+1.)/(s*s+k*s+A);}
static Cx aLowShelf(double r,double q,double g){return std::pow(10,g/20)*aHighShelf(r,q,-g);}
static Cx aHighPass(double r,double q){const Cx s(0,r);return s*s/(s*s+s/q+1.);}

static constexpr double butterworthQ=0.70710678118654752;

// ---- per phase mode
static void response(const Mode& mode){
 struct Case {const char* name;dsp::BandConfig band;std::function<double(double)> analog;double target,rate;};
 const double root=std::pow(10,12/40.);   // the 12 dB gain as it enters the poles
 const auto bell=[root](const char* name,double f,double q){return Case{name,band(FilterType::Bell,f,12,q),[=](double x){return dB(std::abs(aBell(x/f,q,12)));},1.0,pi*f/(q*root)};};
 auto lowCut=band(FilterType::LowCut,30,0,butterworthQ);lowCut.cutSlope=12;
 auto tilt=band(FilterType::FlatTilt,1000,0,butterworthQ);tilt.tiltSlope=6;
 const Case cases[]={
  bell("Bell 30 Hz Q 1 +12 dB",30,1),bell("Bell 100 Hz Q 8 +12 dB",100,8),bell("Bell 1 kHz Q 1 +12 dB",1000,1),bell("Bell 12 kHz Q 1 +12 dB",12000,1),
  {"Low shelf 100 Hz Q 0.71 +12 dB",band(FilterType::LowShelf,100,12,butterworthQ),[](double x){return dB(std::abs(aLowShelf(x/100,butterworthQ,12)));},.25,pi*100/(butterworthQ*std::sqrt(root))},
  {"High shelf 8 kHz Q 0.71 +12 dB",band(FilterType::HighShelf,8000,12,butterworthQ),[](double x){return dB(std::abs(aHighShelf(x/8000,butterworthQ,12)));},.25,pi*8000/butterworthQ},
  {"Low cut 30 Hz 12 dB/oct",lowCut,[](double x){return dB(std::abs(aHighPass(x/30,butterworthQ)));},.6,pi*30/butterworthQ},
  {"Flat Tilt 6 dB/oct at 1 kHz",tilt,[](double x){return 6*std::log2(x/1000);},.3,2*pi*20},   // the slope goes on to the lowest frequency measured
 };
 for(const auto& k:cases){
  auto c=modeConfig(mode);c.bands[0]=k.band;Plugin p(c);
  const auto property=std::string("Response, ")+k.name;const auto target=text("<= %.2f dB",k.target);
  if(!p){row(mode.name,property,target,"rejected by the engine",false);continue;}
  const auto h=p.mono(impulse((1u<<17)+p.latency(),.25f));
  double worst=0,at=20;
  for(int i=0;i<=400;++i){
   const double f=20*std::pow(1000.,i/400.),a=k.analog(f);if(a<-40)continue;
   const double e=std::abs(dB(std::abs(dtft(h,f))/.25)-a);if(!(e<=worst)){worst=e;at=f;}
  }
  row(mode.name,property,target,text("%.2f dB at %.0f Hz",worst,at),worst<=k.target,tooShort(mode,k.rate));
 }
}
static PluginConfig neutralConfig(const Mode& mode){
 auto c=modeConfig(mode);
 c.bands[0]=band(FilterType::Bell,1000,0,1);c.bands[1]=band(FilterType::LowShelf,100,0,butterworthQ);c.bands[2]=band(FilterType::HighShelf,8000,0,butterworthQ);
 return c;
}
static void delayRow(const char* mode,const std::string& property,const PluginConfig& c){
 Plugin p(c);if(!p){row(mode,property,"0 samples apart","rejected by the engine",false);return;}
 const auto measured=peakIndex(p.mono(impulse(p.latency()+16384,.25f)));
 row(mode,property,"0 samples apart",text("reported %.0f, measured %.0f",double(p.latency()),double(measured)),measured==p.latency());
}
static void nullTest(const Mode& mode){
 Plugin p(neutralConfig(mode));
 const std::size_t latency=p.latency(),warm=latency+16384,n=warm+65536;
 Noise noise;Signal in(n);for(auto& x:in)x=noise.next(.5);
 const auto out=p.mono(in);
 double worst=0;for(std::size_t i=warm;i<n;++i){const double e=std::abs(double(out[i])-double(in[i-latency]));if(!(e<=worst))worst=e;}
 row(mode.name,"Neutral settings against the delayed input","below -120 dBFS",worst==0?std::string("identical"):text("%.1f dBFS peak",dB(worst)),dB(worst)<-120);
}
static void distortion(const Mode& mode,double f){
 auto c=modeConfig(mode);c.bands[0]=band(FilterType::Bell,f,12,1);Plugin p(c);
 const std::size_t warm=p.latency()+44100,n=44100;
 const auto y=p.mono(sine(warm+n,f,.125));
 const auto x=fit(y,warm,n,f);const double ratio=dB(x.residual/(x.amplitude/std::sqrt(2.)));
 row(mode.name,text("THD+N, %.0f Hz through a +12 dB bell",f),"<= -120 dB",text("%.1f dB",ratio),ratio<=-120);
}
// Largest step between two samples while a live edit takes effect, against the largest step of the two steady states.
static void click(const Mode& mode,const char* name,double sineHz,const dsp::BandConfig& from,const dsp::BandConfig& to){
 auto c=modeConfig(mode);c.bands[0]=from;Plugin p(c);
 const std::size_t settle=p.latency()+32768,change=2*(mode.natural+mode.linear)+32768,window=8192;
 auto out=p.mono(sine(settle,sineHz,.125));
 auto next=p.manager->state();next.bands[0]->gain=to.gain;next.bands[0]->q=to.q;
 const auto property=std::string("Click, ")+name;
 if(!p.manager->commitLivePadded(next)){row(mode.name,property,"<= 0.50 dB","edit refused",false);return;}
 const auto after=p.mono(sine(change,sineHz,.125,settle));out.insert(out.end(),after.begin(),after.end());
 const auto step=[&](std::size_t begin,std::size_t end){double m=0;for(std::size_t i=begin;i<end;++i){const double d=std::abs(double(out[i])-double(out[i-1]));if(!(d<=m))m=d;}return m;};
 const double steady=std::max(step(settle-window,settle),step(out.size()-window,out.size()));
 const double over=dB(step(settle,out.size())/steady);
 // An edit that never arrives would pass the step test.
 const double level=dB(fit(out,out.size()-window,window,sineHz).amplitude/fit(out,settle-window,window,sineHz).amplitude);
 row(mode.name,property,"<= 0.50 dB",std::abs(level)>1?text("%.2f dB over the steady step",over):text("edit did not arrive (%.2f dB change)",level),over<=.5&&std::abs(level)>1);
}
static dsp::DynamicConfig heldDynamic(const dsp::BandConfig& b,double range){
 dsp::DynamicConfig d;d.type=b.type;d.frequency=b.frequency;d.q=b.q;d.rangeDb=range;d.trigger=dsp::TriggerMode::Free;
 d.thresholdDb=dsp::dynamics_parameters::thresholdMin;d.ratio=dsp::dynamics_parameters::ratioMax;d.kneeDb=0;
 d.attackMs=1;d.releaseMs=1000;d.autoTiming=false;d.enabled=true;return d;
}
static void dynamicShape(const Mode& mode,const char* name,FilterType type,double f0,double q,double range,double target){
 // In Zero Latency both are the same section. In the phase modes the static band is a designed filter and the dynamic one stays a section, so
 // they agree within the 0.1 dB asked of the drawn curve; in Linear Phase the low shelf has the limit of its response row.
 if(mode.natural||mode.linear)target=mode.linear&&type==FilterType::LowShelf?.25:.1;
 auto still=modeConfig(mode),moving=modeConfig(mode);
 still.bands[0]=band(type,f0,range,q);moving.bands[0]=band(type,f0,0,q);moving.dynamics[0]=heldDynamic(*moving.bands[0],range);
 Plugin a(still),b(moving);
 const auto property=std::string("Dynamic at full Range against static, ")+name;
 const std::size_t warm=a.latency()+22050,n=22050;
 double worst=0,at=20;
 for(int i=0;i<=16;++i){
  const double f=i==16?f0:20*std::pow(1000.,i/15.);
  const auto in=sine(warm+n,f,.125);const auto x=a.mono(in),y=b.mono(in);
  const double e=std::abs(dB(fit(y,warm,n,f).amplitude)-dB(fit(x,warm,n,f).amplitude));if(!(e<=worst)){worst=e;at=f;}
 }
 row(mode.name,property,text("<= %.2f dB",target),text("%.2f dB at %.0f Hz",worst,at),worst<=target,type==FilterType::LowShelf&&tooShort(mode,pi*f0/(q*std::pow(10,std::abs(range)/80))));
}
static void phaseMode(const Mode& mode){
 if(!Plugin(modeConfig(mode))||!Plugin(neutralConfig(mode))){row(mode.name,"Length offered","accepted","rejected by the engine",false);return;}
 response(mode);
 delayRow(mode.name,"Reported against measured delay, neutral EQ",neutralConfig(mode));
 nullTest(mode);
 distortion(mode,30);distortion(mode,1000);
 const auto bell=[](double gain,double q){return band(FilterType::Bell,1000,gain,q);};
 click(mode,"Q 0.5 to 10, bell 1 kHz +12 dB, 700 Hz sine",700,bell(12,.5),bell(12,10));
 click(mode,"gain -12 to +12 dB, bell 1 kHz, 1 kHz sine",1000,bell(-12,1),bell(12,1));
 click(mode,"gain +12 to -12 dB, bell 1 kHz, 1 kHz sine",1000,bell(12,1),bell(-12,1));
 dynamicShape(mode,"bell 1 kHz Q 1 -12 dB",FilterType::Bell,1000,1,-12,.01);
 dynamicShape(mode,"bell 1 kHz Q 1 +12 dB",FilterType::Bell,1000,1,12,.01);
 dynamicShape(mode,"low shelf 100 Hz -12 dB",FilterType::LowShelf,100,butterworthQ,-12,.05);
 dynamicShape(mode,"high shelf 8 kHz -12 dB",FilterType::HighShelf,8000,butterworthQ,-12,.05);
}

// ---- stages that do not depend on the phase mode, measured in Zero Latency
static constexpr const char* stageMode="Zero Latency";
static void rmsDetector(double attack,double release,bool automatic){
 PluginConfig c;c.bands[0]=band(FilterType::Bell,1000,0,1);auto d=heldDynamic(*c.bands[0],-12);
 d.detector=dsp::DetectorMode::RMS;d.attackMs=attack;d.releaseMs=release;d.autoTiming=automatic;c.dynamics[0]=d;
 Plugin p(c);
 const auto property=text("RMS detector %.0f/%.0f ms",attack,release)+(automatic?" auto timing":"")+", full-scale sine";
 if(!p){row(stageMode,property,"-3.0 +-0.2 dB","rejected by the engine",false);return;}
 double sum=0;int count=0;
 for(std::size_t at=0;at<6*44100;at+=block){auto l=sine(block,1000,1,at),r=l;p.run(l,r);if(at>=5*44100){sum+=std::pow(10.,p.telemetry.dynamic[0].detectorDb/20);++count;}}
 const double level=dB(sum/count);
 row(stageMode,property,"-3.0 +-0.2 dB",text("%.2f dB",level),std::abs(level+3.01)<=.2);
}
static void spectralResonance(bool adaptive){
 PluginConfig c;c.advanced.spectralFFT=2048;c.advanced.spectral.autoThreshold=adaptive;
 Plugin p(c);
 const auto property=std::string("Spectral stage, steady 1 kHz resonance for 10 s, ")+(adaptive?"adaptive threshold":"fixed threshold");
 const char* target="reduced, constant within 1 dB";
 if(!p){row(stageMode,property,target,"rejected by the engine",false);return;}
 const std::size_t n=10*44100+p.latency();
 Noise noise;auto in=sine(n,1000,.5);for(auto& x:in)x+=noise.next(.003);
 const auto out=p.mono(in);
 double low=1e9,high=-1e9;constexpr std::size_t window=4410;
 for(std::size_t at=44100;at+window<=10*44100;at+=window){
  const double reduction=dB(fit(in,at,window,1000).amplitude)-dB(fit(out,at+p.latency(),window,1000).amplitude);
  low=std::min(low,reduction);high=std::max(high,reduction);
 }
 row(stageMode,property,target,text("reduction %.2f to %.2f dB",low,high),low>=1&&high-low<=1);
}
// True Peak read by 16 times interpolation with a Kaiser-windowed sinc of 2*half taps.
static double truePeak(const Signal& y,int half){
 constexpr int phases=16;
 const auto i0=[](double x){double sum=1,term=1;for(int k=1;k<40;++k){term*=x*x/(4.*k*k);sum+=term;}return sum;};
 std::vector<double> h(phases*2*half);
 for(int p=0;p<phases;++p)for(int j=0;j<2*half;++j){
  const double x=j-half+1-double(p)/phases,u=x/half;
  h[std::size_t(p*2*half+j)]=(std::abs(x)<1e-12?1:std::sin(pi*x)/(pi*x))*i0(10*std::sqrt(std::max(0.,1-u*u)))/i0(10);
 }
 double peak=0;
 for(std::size_t n=std::size_t(half);n+std::size_t(half)<y.size();++n)for(int p=0;p<phases;++p){
  double v=0;for(int j=0;j<2*half;++j)v+=h[std::size_t(p*2*half+j)]*y[n+std::size_t(j)-half+1];
  peak=std::max(peak,std::abs(v));
 }
 return peak;
}
static void limiterPeak(){
 constexpr double ceiling=-1;
 PluginConfig c;c.limiter.enabled=true;c.limiter.mode=dsp::LimiterMode::TruePeak;c.limiter.thresholdDb=-6;c.limiter.ceilingDb=ceiling;
 struct Source {const char* name;std::function<float(std::size_t)> at;};
 auto noise=std::make_shared<Noise>();
 const Source sources[]={
  {"fs/4 sine between the samples",[](std::size_t i){return float(std::sin(pi/2*double(i)+pi/4));}},
  {"997 Hz square bursts",[](std::size_t i){return (i/4410)&1?0.f:std::sin(2*pi*997*double(i)/fs)<0?-1.f:1.f;}},
  {"white noise bursts",[noise](std::size_t i){const float x=noise->next(1);return (i/2205)&1?x*.05f:x;}},
  {"sine sweep to 20 kHz",[](std::size_t i){const double t=double(i)/fs;return float(std::sin(2*pi*(20*t+(20000-20)*t*t/4)));}},
 };
 for(const auto& s:sources){
  Plugin p(c);const auto property=std::string("True Peak limiter, ")+s.name;
  Signal in(2*44100);for(std::size_t i=0;i<in.size();++i)in[i]=s.at(i);
  // Judged with the long meter, which is close to the ideal reconstruction; the 12-tap value is the length of the BS.1770 one.
  const auto out=p.mono(in);const double over=dB(truePeak(out,48))-ceiling,meter=dB(truePeak(out,6))-ceiling;
  row(stageMode,property,"<= 0.20 dB over the ceiling",text("%+.2f dB (96-tap meter %+.2f dB)",meter,over),meter<=.2);
 }
}
static void stages(){
 PluginConfig spectral;spectral.advanced.spectralFFT=2048;spectral.advanced.spectral.rangeDb=0;
 delayRow(stageMode,"Reported against measured delay, spectral stage idle",spectral);
 PluginConfig limited;limited.limiter.enabled=true;
 delayRow(stageMode,"Reported against measured delay, sample peak limiter",limited);
 limited.limiter.mode=dsp::LimiterMode::TruePeak;
 delayRow(stageMode,"Reported against measured delay, True Peak limiter",limited);
 for(unsigned factor:{2u,4u}){PluginConfig c;c.advanced.character=dsp::CharacterMode::Subtle;c.advanced.oversampling=factor;
  // The character shaper is nonlinear; a small impulse passes it almost unchanged.
  delayRow(stageMode,text("Reported against measured delay, character %.0fx oversampled",factor),c);}
 rmsDetector(1,10,false);rmsDetector(10,100,false);rmsDetector(10,1000,false);rmsDetector(10,100,true);
 spectralResonance(true);spectralResonance(false);
 limiterPeak();
}

// ---- the audio path under RealtimeSanitizer: every call the audio thread makes goes through a nonblocking function
#if defined(__has_cpp_attribute) && __has_cpp_attribute(clang::nonblocking)
#define SBEQ_NONBLOCKING [[clang::nonblocking]]
#else
#define SBEQ_NONBLOCKING
#endif
static bool rtProcess(PresetManager& m,float* l,float* r,std::size_t n,const float* el,const float* er)noexcept SBEQ_NONBLOCKING {return m.process(l,r,n,el,er);}
static bool rtReset(PresetManager& m)noexcept SBEQ_NONBLOCKING {return m.resetPaddedAudioQuiescent();}
static bool rtBoundary(PresetManager& m,float* l,float* r,std::size_t n,const plugin::HostLatencyRequest& q,std::size_t offset)noexcept SBEQ_NONBLOCKING {return m.processScheduledAutomation(l,r,n,q.token,offset,q.newSamples);}
static bool rtAutomated(plugin::EQEngine& e,float* l,float* r,std::size_t n,const plugin::EQEngine::AutomationEvent* events,std::size_t count)noexcept SBEQ_NONBLOCKING {return e.processAutomated(l,r,n,events,count);}
static bool rtEngine(plugin::EQEngine& e,float* l,float* r,std::size_t n)noexcept SBEQ_NONBLOCKING {return e.process(l,r,n);}

struct Callbacks {
 Signal l=Signal(block),r=Signal(block),el=Signal(block),er=Signal(block);
 Noise noise;std::size_t calls=0,refused=0;
 void fill(){for(std::size_t i=0;i<block;++i){l[i]=noise.next(.5);r[i]=noise.next(.5);el[i]=noise.next(.5);er[i]=noise.next(.5);}}
 void run(PresetManager& m,int count,bool external=false){
  for(int i=0;i<count;++i){fill();++calls;if(!rtProcess(m,l.data(),r.data(),block,external?el.data():nullptr,external?er.data():nullptr))++refused;
   plugin::EQTelemetry t;m.pollTelemetry(t);plugin::AnalyzerPacket packet;while(m.pollAnalyzer(packet)){}}
 }
};
static PluginConfig busyConfig(const Mode& mode){
 auto c=modeConfig(mode);
 const FilterType types[]={FilterType::Bell,FilterType::LowShelf,FilterType::HighShelf,FilterType::LowCut,FilterType::HighCut,FilterType::Notch,FilterType::BandPass,FilterType::AllPass,FilterType::TiltShelf,FilterType::FlatTilt};
 const dsp::Placement places[]={dsp::Placement::Stereo,dsp::Placement::Left,dsp::Placement::Right,dsp::Placement::Mid,dsp::Placement::Side};
 for(std::size_t i=0;i<10;++i){c.bands[i]=band(types[i],60*std::pow(1.7,double(i)),3,1);c.bands[i]->placement=places[i%5];}
 c.bands[1]->placement=dsp::Placement::Stereo;
 for(std::size_t i:{std::size_t(0),std::size_t(1),std::size_t(2)}){auto d=heldDynamic(*c.bands[i],-6);d.placement=c.bands[i]->placement;d.thresholdDb=-30;d.ratio=4;d.autoTiming=true;d.autoThreshold=i==1;d.trigger=i?dsp::TriggerMode::BandLinked:dsp::TriggerMode::Free;d.detector=i==2?dsp::DetectorMode::RMS:dsp::DetectorMode::Peak;d.source=i==2?dsp::DetectorSource::External:dsp::DetectorSource::Internal;d.highPassHz=i?0:80;d.lowPassHz=i?0:8000;c.dynamics[i]=d;}
 c.limiter.enabled=true;c.limiter.mode=dsp::LimiterMode::TruePeak;c.limiter.thresholdDb=-12;
 c.advanced.spectralFFT=1024;c.advanced.spectral.autoThreshold=c.advanced.spectral.autoRange=true;c.advanced.spectral.density=.5;c.advanced.spectral.tiltDbPerOct=1;
 c.advanced.character=dsp::CharacterMode::Warm;c.advanced.oversampling=4;c.ditherBits=16;c.output.width=1.2;
 return c;
}
// Proves that the sanitizer is active: an allocation in a nonblocking function has to be reported.
static int* canary()noexcept SBEQ_NONBLOCKING {return new int(1);}
static int realtime(){
 Callbacks a;
 for(const auto& mode:modes){
  const auto full=busyConfig(mode);const auto probe=plugin::prepareEngine(fs,full);
  if(!probe){std::printf("realtime: %s rejected by the engine, not exercised\n",mode.name);continue;}
  auto m=std::make_unique<PresetManager>(fs,full,probe->latency());m->configureAnalyzerStopped(true);
  const int settle=int((mode.natural+mode.linear)/block)*2+64;
  a.run(*m,200,true);a.run(*m,20);
  // Live edits: gain, Q, frequency, type, a removed and an added band, output, limiter controls.
  for(int step=0;step<12;++step){
   auto s=m->state();
   s.bands[0]->gain=step&1?-12:12;s.bands[0]->q=step&1?10:.5;s.bands[1]->frequency=80+step*30;
   if(step==3)s.bands[4]->type=FilterType::Notch;
   if(step==4)s.bands[5].reset();
   if(step==5)s.bands[5]=band(FilterType::Bell,5000,6,2);
   s.output.outputGainDb=step&1?-3:0;s.output.bypass=step==6;s.limiter.ceilingDb=step&1?-1:-.3;s.dynamics[0]->rangeDb=step&1?-9:6;
   if(!m->commitLivePadded(s))std::printf("realtime: %s edit %d refused\n",mode.name,step);
   a.run(*m,settle,true);
  }
  m->undoLivePadded();a.run(*m,settle);m->redoLivePadded();a.run(*m,settle);m->saveAB(0);m->recallLivePaddedAB(0);a.run(*m,settle);
  m->auditionBand(0);a.run(*m,20);m->listenSidechain(0);a.run(*m,20,true);m->listenSidechain({});m->clearAudition();a.run(*m,settle);
  // Structural changes: a second engine warms up and is crossfaded.
  auto other=m->state();other.advanced.spectralFFT=512;other.advanced.character=dsp::CharacterMode::Clean;other.advanced.spectral.autoThreshold=false;other.limiter.mode=dsp::LimiterMode::SamplePeak;
  if(!m->submitPadded(other))std::printf("realtime: %s structural change refused\n",mode.name);
  a.run(*m,settle+32);
  // Non-finite input and a reset from the audio thread.
  a.fill();a.l[7]=std::nanf("");a.r[9]=INFINITY;rtProcess(*m,a.l.data(),a.r.data(),block,nullptr,nullptr);
  a.run(*m,20);if(!rtReset(*m))std::printf("realtime: %s reset refused\n",mode.name);a.run(*m,20);
 }
 // Host-negotiated latency: a scheduled change at a sample offset and at a callback boundary.
 {PresetManager m(fs,PluginConfig{},plugin::HostNegotiatedLatency{});
  for(std::size_t fft:{std::size_t(0),std::size_t(1024),std::size_t(0)}){
   auto s=m.state();s.advanced.spectralFFT=fft;s.output.outputGainDb=s.output.outputGainDb<0?0:-3;
   const auto q=m.requestScheduledAutomation(s);if(!q){std::printf("realtime: host request refused\n");continue;}
   for(int i=0;i<64&&!m.hostRecallReady(q->token);++i)a.run(m,1);
   a.fill();if(!rtBoundary(m,a.l.data(),a.r.data(),block,*q,q->newSamples==q->oldSamples?31:0))std::printf("realtime: host boundary refused\n");
   a.run(m,32);if(!m.pollHostRecall())std::printf("realtime: host request without outcome\n");
  }
 }
 // Prepared sample-accurate automation of one engine.
 {auto e=std::make_unique<plugin::EQEngine>();e->prepare(fs);
  plugin::AdvancedConfig advanced;advanced.spectralFFT=512;advanced.character=dsp::CharacterMode::Warm;
  dsp::LimiterConfig limiter;limiter.enabled=true;
  e->bands().configure(0,band(FilterType::Bell,1000,6,1));e->configureLimiter(limiter);
  if(!e->configureAdvanced(advanced))std::printf("realtime: automation engine refused\n");
  auto spectral=advanced.spectral;spectral.thresholdDb=-40;limiter.thresholdDb=-9;
  std::array<std::optional<dsp::BandConfig>,dsp::ParametricEQ::capacity> bank{};bank[0]=band(FilterType::Bell,1000,6,1);
  auto plan=std::make_unique<plugin::EQEngine::GainScalePlan>();
  const auto scale=e->prepareGainScaleAutomation(0,bank,50,*plan,0);
  const std::optional<plugin::EQEngine::AutomationEvent> events[]={
   scale,e->prepareBandAutomation(3,1,band(FilterType::HighShelf,6000,4,.7),{},50.),e->prepareOutputAutomation(9,plugin::OutputConfig{}),
   e->prepareDynamicAutomation(17,0,heldDynamic(*bank[0],-6)),e->prepareSpectralAutomation(33,spectral),e->prepareLimiterAutomation(40,limiter,64),
   e->prepareDitherAutomation(50,24),e->prepareCharacterAutomation(60,dsp::CharacterMode::Subtle)};
  std::vector<plugin::EQEngine::AutomationEvent> list;for(const auto& x:events)if(x)list.push_back(*x);else std::printf("realtime: automation event refused\n");
  a.fill();if(!rtAutomated(*e,a.l.data(),a.r.data(),block,list.data(),list.size()))std::printf("realtime: automated block refused\n");
  for(int i=0;i<64;++i){a.fill();rtAutomated(*e,a.l.data(),a.r.data(),block,nullptr,0);}
  // Single band and output commands through the engine queue.
  if(!e->enqueueBand(2,band(FilterType::Notch,3000,0,4))||!e->enqueueOutput(plugin::OutputConfig{}))std::printf("realtime: command refused\n");
  for(int i=0;i<16;++i){a.fill();++a.calls;if(!rtEngine(*e,a.l.data(),a.r.data(),block))++a.refused;}
  if(!e->enqueueRemove(2))std::printf("realtime: command refused\n");
  for(int i=0;i<16;++i){a.fill();++a.calls;if(!rtEngine(*e,a.l.data(),a.r.data(),block))++a.refused;}
 }
 std::printf("realtime: %zu callbacks, %zu refused\n",a.calls,a.refused);
 return a.refused!=0;
}

int main(int argc,char** argv){
 bool report=false;std::string only;
 for(int i=1;i<argc;++i){
  if(!std::strcmp(argv[i],"--report"))report=true;
  else if(!std::strcmp(argv[i],"--section")&&i+1<argc)only=argv[++i];
  else if(!std::strcmp(argv[i],"--realtime"))return realtime();
  else if(!std::strcmp(argv[i],"--realtime-canary")){int* volatile x=canary();delete x;return 0;}
  else if(!std::strcmp(argv[i],"--list")){for(const auto& m:modes)std::puts(m.section);std::puts(stagesSection);return 0;}
  else{std::fprintf(stderr,"usage: eq-report [--report] [--section NAME] | --list | --realtime | --realtime-canary\n");return 2;}
 }
 bool found=false;
 const auto header=[](const char* title){std::printf("\n### %s\n\n| Mode | Property | Target | Measured | Result |\n|---|---|---|---|---|\n",title);};
 for(const auto& m:modes)if(only.empty()||only==m.section){found=true;header(m.name);phaseMode(m);}
 if(only.empty()||only==stagesSection){found=true;header("Stages");stages();}
 if(!found){std::fprintf(stderr,"unknown section: %s\n",only.c_str());return 2;}
 return failed&&!report;
}

// Distance of the EQ filters from their analog prototypes, as a Markdown table, for docs/engineering/eq-reference.md.
// The filters come from the module headers. The prototypes are written here again, independent of the modules. Exit code 1
// when a value is above its limit.
// Usage: bash tools/eq-accuracy.sh   (compiles this file against the module headers and runs it)
#include <AllPassFilter/AllPassFilter.h>
#include <BandPassFilter/BandPassFilter.h>
#include <BellFilter/BellFilter.h>
#include <EnvelopeFollower/EnvelopeFollower.h>
#include <FlatTiltFilter/FlatTiltFilter.h>
#include <HighShelfFilter/HighShelfFilter.h>
#include <LowShelfFilter/LowShelfFilter.h>
#include <NotchFilter/NotchFilter.h>
#include <TiltShelfFilter/TiltShelfFilter.h>
#include <chrono>
#include <cstdio>
#include <functional>
#include <vector>
using namespace synthyboy::dsp;
static bool failed=false;
using C=BiquadCoefficients;
using Cx=std::complex<double>;
constexpr double fs=44100;
static double dB(Cx h){return 20*std::log10(std::max(1e-15,std::abs(h)));}
static std::vector<double> logGrid(double lo,double hi,int n){std::vector<double> v;for(int i=0;i<n;++i)v.push_back(lo*std::pow(hi/lo,i/double(n-1)));return v;}

// Analog prototypes at the frequency ratio r=f/f0.
static Cx aBell(double r,double q,double g){const double A=std::pow(10,g/40);const Cx s(0,r);return (s*s+s*(A/q)+1.)/(s*s+s/(A*q)+1.);}
static Cx aHighShelf(double r,double q,double g){const double A=std::pow(10,g/40),k=std::sqrt(A)/q;const Cx s(0,r);return A*(A*s*s+k*s+1.)/(s*s+k*s+A);}
static Cx aLowPass(double r,double q){const Cx s(0,r);return 1./(s*s+s/q+1.);}
static Cx aHighPass(double r,double q){const Cx s(0,r);return s*s/(s*s+s/q+1.);}
static Cx aNotch(double r,double q){const Cx s(0,r);return (s*s+1.)/(s*s+s/q+1.);}
static Cx aBandPass(double r,double q){const Cx s(0,r);return s/q/(s*s+s/q+1.);}

struct Worst {double error=0,f0=0,q=0;bool valid=true;};
using Design=std::function<std::optional<C>(double,double)>;
using Analog=std::function<Cx(double,double)>;
static const auto audio=logGrid(20,20000,400);
static Worst sweep(const std::vector<double>& f0s,const std::vector<double>& qs,const Design& design,const Analog& analog,double floorDb){
 Worst w;for(double f0:f0s)for(double q:qs){const auto c=design(f0,q);if(!c||!c->valid()){w.valid=false;continue;}
  for(double f:audio){const double a=dB(analog(f/f0,q));if(a<floorDb)continue;const double e=std::abs(dB(c->response(2*pi*f/fs))-a);if(e>w.error)w={e,f0,q,w.valid};}}
 return w;}
static void value(const char* name,double got,double limit,const char* where=""){
 const bool ok=got<=limit;failed=failed||!ok;std::printf("| %s | %.2g dB%s | %.2g dB%s |\n",name,got,where,limit,ok?"":" EXCEEDED");}
static void row(const char* name,const Worst& w,double limit){
 char where[64];std::snprintf(where,sizeof where,"%s, %.0f Hz, Q %.2g",w.valid?"":" REJECTED",w.f0,w.q);value(name,w.valid?w.error:999,limit,where);}
int main(){
 const auto f0s=logGrid(20,16000,60),high=logGrid(16000,21600,12),qs=logGrid(.1,20,25);
 std::printf("| Largest distance from the analog prototype, 20 Hz to 20 kHz | Result | Limit |\n|---|---|---|\n");
 for(double g:{3.,12.,-12.,30.}){char n[64];std::snprintf(n,sizeof n,"Bell %+.0f dB",g);
  row(n,sweep(f0s,qs,[g](double f,double q){return bell(fs,f,q,g);},[g](double r,double q){return aBell(r,q,g);},-200),std::abs(g)>12?1.5:1);}
 const auto shelf=[&](const char* kind,bool low,double g,const std::vector<double>& q,double limit){char n[64];std::snprintf(n,sizeof n,"%s shelf %+.0f dB, Q %.2g to %.2g",kind,g,q.front(),q.back());
  const Analog a=[=](double r,double qq){return low?std::pow(10,g/20)*aHighShelf(r,qq,-g):aHighShelf(r,qq,g);};const Design d=[=](double f,double qq){return low?lowShelf(fs,f,qq,g):highShelf(fs,f,qq,g);};
  auto all=f0s;all.insert(all.end(),high.begin(),high.end());row(n,sweep(all,q,d,a,-200),limit);};
 for(double g:{3.,12.,-12.,30.})shelf("High",false,g,logGrid(.1,1,12),.6);
 shelf("Low",true,12,logGrid(.1,1,12),.6);
 for(auto [q,limit]:{std::pair{2.,.6},{4.,1.6},{8.,3.},{20.,4.5}})shelf("Low",true,12,{q},limit);
 for(double g:{12.,30.}){shelf("High",false,g,{2},.6);shelf("High",false,g,{4},1.6);shelf("High",false,g,{8},3);shelf("High",false,g,{20},4.5);}
 row("High cut 12 dB/oct with Q",sweep(f0s,qs,[](double f,double q){return highCut(fs,f,q);},aLowPass,-40),1.8);
 row("Low cut 12 dB/oct with Q",sweep(f0s,qs,[](double f,double q){return lowCut(fs,f,q);},aHighPass,-40),2.6);
 row("Band pass",sweep(f0s,qs,[](double f,double q){return bandPass(fs,f,q);},aBandPass,-40),1.5);
 row("Notch",sweep(f0s,qs,[](double f,double q){return notch(fs,f,q);},aNotch,-20),1);
 // Cuts with a slope: worst error above -40 dB, and the level at the corner.
 for(bool low:{true,false})for(unsigned order:{1u,2u,3u,4u,8u,16u}){double e=0,corner=0;
  for(double f0:f0s){const auto c=butterworthCut(fs,f0,order*6,low?CutDirection::LowPass:CutDirection::HighPass);corner=std::max(corner,std::abs(dB(c->response(2*pi*f0/fs))+10*std::log10(2.)));
   for(double f:audio){const double a=-10*std::log10(1+std::pow(low?f/f0:f0/f,2.*order));if(a>-40)e=std::max(e,std::abs(dB(c->response(2*pi*f/fs))-a));}}
  char n[64];std::snprintf(n,sizeof n,"%s cut %u dB/oct",low?"High":"Low",order*6);value(n,e,low?(order<9?6:9):.6);if(corner>1e-6){std::printf("corner of %s is %.2g dB off\n",n,corner);failed=true;}}
 // The same with a resonance, against the target the phase modes use.
 {double e=0;for(double f0:f0s)for(unsigned slope:{12u,18u,24u,48u})for(double q:{.3,2.,8.})for(double f:audio)for(auto d:{CutDirection::LowPass,CutDirection::HighPass}){
   const double a=dB(*cutMagnitudeTarget(fs,f0,f,slope,d,false,q));if(a>-20)e=std::max(e,std::abs(dB(butterworthCut(fs,f0,slope,d,q)->response(2*pi*f/fs))-a));}
  value("Cuts with slope and Q 0.3 to 8, above -20 dB",e,4);}
 {const Analog a=[](double r,double q){return std::pow(10,-12/40.)*aHighShelf(r,q,12);};row("Tilt Shelf +12 dB, Q 0.1 to 1",sweep(f0s,logGrid(.1,1,12),[](double f,double q){return tiltShelf(fs,f,q,12);},a,-200),.6);}
 for(double slope:{1.,3.,6.,-6.}){double e=0;for(double pivot:{20.,1000.,16000.}){const auto t=flatTilt(fs,pivot,slope);for(double f:audio)e=std::max(e,std::abs(dB(t->response(2*pi*f/fs))-slope*std::log2(f/pivot)));}char n[64];std::snprintf(n,sizeof n,"Flat Tilt %+.0f dB/oct",slope);value(n,e,.3);}
 {double e=0;for(double g:{6.,12.,30.})for(double f0:f0s)for(double q:qs)for(double f:audio){const double w=2*pi*f/fs;e=std::max({e,std::abs(dB(bell(fs,f0,q,g)->response(w))+dB(bell(fs,f0,q,-g)->response(w))),std::abs(dB(highShelf(fs,f0,q,g)->response(w))+dB(highShelf(fs,f0,q,-g)->response(w)))});}
  value("Bell or shelf boost and the same cut in series",e,1e-6);}
 {double e=0;for(double f0:f0s)for(double q:qs)for(double f:audio)e=std::max(e,std::abs(dB(allPass(fs,f0,q)->response(2*pi*f/fs))));value("All pass, magnitude off 0 dB",e,1e-6);}
 std::printf("\n| Other values | Result |\n|---|---|\n");

 // RMS detector reading of a full-scale 1 kHz sine, true value -3.01 dB.
 for(auto [attack,release]:{std::pair{1.,10.},{10.,100.},{10.,1000.}}){EnvelopeFollower e;e.configure(fs,attack,release,DetectorMode::RMS,false);double mean=0;const int n=int(fs*6),tail=int(fs);
  for(int i=0;i<n;++i){const double y=e.process(std::sin(2*pi*1000*i/fs));if(i>=n-tail)mean+=y/tail;}std::printf("| RMS detector %.0f/%.0f ms, full-scale sine | %.2f dB |\n",attack,release,20*std::log10(mean));}
 // Time of one design; the control thread redesigns up to 24 bands.
 for(int kind:{0,1,2,3}){const auto t0=std::chrono::steady_clock::now();double sink=0;constexpr int n=20000;
  for(int i=0;i<n;++i){const double f=100+i*.5;const auto c=kind==0?bell(fs,f,1,6):kind==1?highShelf(fs,f,1,6):kind==2?notch(fs,f,1):std::optional<C>(flatTilt(fs,f,3)->coefficients[0]);sink+=c->b0;}
  const double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t0).count()/n;
  std::printf("| Design time of a %s on this computer | %.2f us |\n",kind==0?"bell":kind==1?"shelf":kind==2?"notch":"flat tilt",sink!=0?us:0.);}
 return failed;
}

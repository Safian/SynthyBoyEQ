#include <cstdlib>
#include <iostream>
#include <cmath>
#include <array>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <SpectrumAnalyzer/SpectrumAnalyzer.h>
using namespace synthyboy::dsp;
int main(){
const std::size_t n=1024;SpectrumAnalyzer a(n);std::vector<float>x(n);std::vector<double>m(a.bins());for(std::size_t i=0;i<n;++i)x[i]=.5f*std::sin(6.2831853071795864769*37*i/n);CHECK(a.analyze(x.data(),n,m.data(),m.size()));CHECK(std::abs(m[37]-.5)<1e-8);CHECK(std::abs(m[36]-.25)<1e-8);for(auto&v:x)v=1;CHECK(a.analyze(x.data(),n,m.data(),m.size()));CHECK(std::abs(m[0]-1)<1e-12);CHECK(!a.analyze(x.data(),n,m.data(),2));

std::vector<double>p(a.bins());for(auto w:{WindowFunction::Rectangular,WindowFunction::Hann,WindowFunction::Hamming,WindowFunction::Blackman}){SpectrumAnalyzer z(n,w);for(std::size_t i=0;i<n;++i)x[i]=.5f*std::sin(2*spectrumPi*37*i/n);CHECK(z.analyzeFrame(x.data(),n,m.data(),p.data(),p.size()));CHECK(std::abs(m[37]-.5)<1e-8);double power=0;for(double v:p)power+=v;CHECK(std::abs(power-.125)<1e-8);for(auto& v:x)v=1;CHECK(z.analyzeFrame(x.data(),n,m.data(),p.data(),p.size()));power=0;for(double v:p)power+=v;CHECK(std::abs(power-1)<1e-10);CHECK(z.complexBins());}
// A direct DFT of a noncoherent tone pair checks leakage and normalization
// all the way to DC/Nyquist. Weak deterministic noise exercises the floor.
{
 constexpr std::size_t length=128;
 const std::array<double,3> rectangular{1,0,0},hann{.5,-.5,0},hamming{.54,-.46,0},blackman{.42,-.5,.08};
 const std::array<std::array<double,3>,4> windows{rectangular,hann,hamming,blackman};
 std::array<float,length> input{};
 std::uint32_t rng=123;
 for(std::size_t i=0;i<length;++i){
  rng=rng*1664525u+1013904223u;
  input[i]=static_cast<float>(.45*std::cos(2*spectrumPi*6.37*i/length)+1e-4*std::sin(2*spectrumPi*47.2*i/length)
     +1e-6*(double(rng)/4294967296.-.5));
 }
 for(std::size_t window=0;window<windows.size();++window){
  SpectrumAnalyzer analyzer(length,static_cast<WindowFunction>(window));
  std::array<double,length/2+1> amplitudes{},powers{};
  CHECK(analyzer.analyzeFrame(input.data(),length,amplitudes.data(),powers.data(),amplitudes.size()));
  std::array<double,length> weighted{};double sum=0,squares=0;
  for(std::size_t i=0;i<length;++i){
   const auto& c=windows[window];
   const double x=2*spectrumPi*i/length,w=c[0]+c[1]*std::cos(x)+c[2]*std::cos(2*x);
   weighted[i]=w*input[i];sum+=w;squares+=w*w;
  }
  for(std::size_t k=0;k<amplitudes.size();++k){
   std::complex<double> direct{};
   for(std::size_t i=0;i<length;++i)direct+=weighted[i]*std::polar(1.,-2*spectrumPi*i*k/length);
   const double side=k==0||k==length/2?1.:2.;
   CHECK(std::abs(amplitudes[k]-side*std::abs(direct)/sum)<1e-14);
   CHECK(std::abs(powers[k]-side*std::norm(direct)/(length*squares))<1e-14);
  }
 }
 SpectrumDisplayState display(2);
 const double loud[]{0.,1.},silent[]{0.,0.};
 double db[2];
 CHECK(display.update(loud,2,0,60)&&display.update(silent,2,60,60)&&display.copyDb(db,2,48000));
 CHECK(std::abs(db[1]+10/std::log(10.))<1e-12);
}
SpectrumDisplayState state(a.bins());for(std::size_t i=0;i<n;++i)x[i]=.5f*std::sin(2*spectrumPi*37.25*i/n);CHECK(a.analyze(x.data(),n,m.data(),m.size()));state.peakHold(true);CHECK(state.update(m.data(),m.size(),10,50));auto peak=state.findPeakNear(37.25*48000/n,48000,.2);CHECK(peak&&std::abs(peak->frequencyHz-37.25*48000/n)<1.5);std::vector<double>db(m.size());CHECK(state.copyDb(db.data(),db.size(),48000));const auto before=db[37];state.freeze(true);std::fill(m.begin(),m.end(),0);CHECK(state.update(m.data(),m.size(),100,0));CHECK(state.copyDb(db.data(),db.size(),48000));CHECK(db[37]==before);state.freeze(false);CHECK(state.update(m.data(),m.size(),100,0));CHECK(state.copyDb(db.data(),db.size(),48000));CHECK(db[37]==-300);CHECK(state.copyDb(db.data(),db.size(),48000,0,true));CHECK(db[37]==before);
SpectrumStream stream(1024,256);unsigned frames=0;std::uint64_t last=0;std::vector<float>zero(2048);auto callback=[&](std::uint64_t end,const double*,const double*,std::size_t){++frames;last=end;};CHECK(stream.push(zero.data(),2048,0,callback));CHECK(frames==5&&last==2048);CHECK(stream.push(zero.data(),512,4096,callback));CHECK(frames==5);CHECK(stream.push(zero.data(),512,4608,callback));CHECK(frames==6&&last==5120);double left[]={1,.5,.5,0},right[]={1,.4,.01,0};std::uint8_t flags[4]={9,9,9,9};CHECK(spectrumCollision(left,right,4,-40,6,flags));CHECK(flags[0]==0&&flags[1]==1&&flags[2]==0&&flags[3]==0);right[2]=NAN;CHECK(!spectrumCollision(left,right,4,-40,6,flags)&&flags[1]==1&&flags[2]==0);CHECK(!spectrumCollision(left,right,4,-40,-1,flags));return EXIT_SUCCESS;
}

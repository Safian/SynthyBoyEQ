#include <cstdlib>
#include <iostream>
#include <cmath>
#include <string_view>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <EQMatch/EQMatch.h>
#include <EQMatch/WavCapture.h>
#include <sstream>
using namespace synthyboy::dsp;
// In-memory RIFF fixture, with an odd-length unknown chunk and a valid pad.
static std::string wave(unsigned bits,unsigned channels,unsigned rate,double amplitude,unsigned kind=1){
 std::string chunks="fmt ";auto put=[](std::string& out,std::uint64_t x,unsigned n){for(unsigned i=0;i<n;++i)out.push_back(static_cast<char>((x>>(8*i))&255));};
 put(chunks,16,4);put(chunks,kind,2);put(chunks,channels,2);put(chunks,rate,4);put(chunks,rate*channels*(bits/8),4);put(chunks,channels*(bits/8),2);put(chunks,bits,2);
 chunks+="JUNK";put(chunks,1,4);chunks.push_back('x');chunks.push_back(0);chunks+="data";put(chunks,512*channels*(bits/8),4);
 const double scale=std::ldexp(1.,bits-1);for(int i=0;i<512;++i)for(unsigned ch=0;ch<channels;++ch){const double x=amplitude*(ch+1)*std::cos(2*pi*1500*i/rate);if(kind==3&&bits==64){std::uint64_t v;std::memcpy(&v,&x,8);put(chunks,v,8);}else if(kind==3){float f=static_cast<float>(x);std::uint32_t v;std::memcpy(&v,&f,4);put(chunks,v,4);}else{const auto v=static_cast<std::int64_t>(std::llround(x*scale))+(bits==8?128:0);put(chunks,static_cast<std::uint32_t>(v),bits/8);}}
 std::string out="RIFF";put(out,static_cast<std::uint32_t>(4+chunks.size()),4);return out+"WAVE"+chunks;
}
int main(int argc,char** argv){
std::vector<MatchPoint> p;auto c=bell(48000,1000,2,6);CHECK(c);for(int i=-20;i<=20;++i){double f=1000*std::pow(2.,i/5.);p.push_back({f,0,20*std::log10(std::abs(c->response(2*pi*f/48000)))});}auto result=matchEQ(48000,p,1);CHECK(result);CHECK(result->bands.size()==1);CHECK(result->finalRms<1e-9);CHECK(result->initialRms>1);CHECK(!matchEQ(48000,p,25));auto zero=matchEQ(48000,p,3,0);CHECK(zero&&zero->bands.empty());
{
 // Cancellation is checked during the inner search, with no partial result.
 int polls=0;
 CHECK(!matchEQ(48000,p,24,1,[&]{return ++polls==7;})&&polls==7);
 CHECK(!matchEQ(48000,p,24,0,[]{return true;}));
 auto retry=matchEQ(48000,p,1,1,[]{return false;});
 CHECK(retry&&retry->finalRms==result->finalRms);
 auto malformed=p;
 malformed[1].frequency=malformed.front().frequency;
 CHECK(!matchEQ(48000,malformed,1));
 malformed=p;malformed[1].referenceDb=NAN;
 CHECK(!matchEQ(48000,malformed,1));
}
{
 // Both shelf signs and shapes must survive a round trip through editable bands.
 for(auto type:{FilterType::LowShelf,FilterType::HighShelf})for(double gain:{6.,-6.}){
  auto target=type==FilterType::LowShelf?lowShelf(48000,1000,std::sqrt(.5),gain)
                                        :highShelf(48000,1000,std::sqrt(.5),gain);
  CHECK(target);
  auto shelf=p;
  for(auto& pt:shelf)pt.referenceDb=20*std::log10(std::abs(target->response(2*pi*pt.frequency/48000)));
  const auto fit=matchEQ(48000,shelf,1);
  CHECK(fit&&fit->bands.size()==1&&fit->bands[0].type==type&&fit->finalRms<1e-4);
 }
}
{
 // Off-grid three-band target. Check the actual cascade rather than its cost estimate.
 const auto low=lowShelf(48000,180,std::sqrt(.5),5);
 const auto mid=bell(48000,900,2,-3);
 const auto high=highShelf(48000,7100,std::sqrt(.5),4);
 CHECK(low&&mid&&high);
 std::vector<MatchPoint> grid;
 for(int k=0;k<64;++k){
  const double f=20*std::pow(1000.,k/63.),w=2*pi*f/48000;
  grid.push_back({f,0,20*std::log10(std::abs(low->response(w)*mid->response(w)*high->response(w)))});
 }
 const auto fit=matchEQ(48000,grid,3);
 CHECK(fit&&fit->bands.size()==3&&fit->finalRms<.1);
 ParametricEQ eq;CHECK(eq.prepare(48000));
 for(std::size_t k=0;k<fit->bands.size();++k){
  ParametricEQ::PreparedBand plan;
  CHECK(ParametricEQ::prepareBand(48000,fit->bands[k],plan)&&eq.applyPrepared(k,plan));
 }
 double energy=0;
 for(auto pt:grid){
  const double error=pt.referenceDb-20*std::log10(std::abs(eq.response(pt.frequency).ll));
  energy+=error*error;
 }
 CHECK(std::abs(std::sqrt(energy/grid.size())-fit->finalRms)<1e-9);
 // Refit on a staggered grid with a low input floor and deterministic level
 // perturbation. Measure the recovered cascade on the original clean grid.
 std::vector<MatchPoint> noisy;
 for(int k=0;k<93;++k){
  const double f=20*std::pow(1000.,(k+.5)/93),w=2*pi*f/48000;
  const double gain=20*std::log10(std::abs(low->response(w)*mid->response(w)*high->response(w)));
  const double source=-95.+6*std::sin(k*.31);
  noisy.push_back({f,source,source+gain+.04*std::sin(k*2.7)});
 }
 const auto noisyFit=matchEQ(48000,noisy,3);
 CHECK(noisyFit&&noisyFit->bands.size()==3);
 CHECK(eq.prepare(48000));
 for(std::size_t k=0;k<noisyFit->bands.size();++k)CHECK(eq.configure(k,noisyFit->bands[k]));
 energy=0;
 for(const auto& pt:grid){
  const double error=pt.referenceDb-20*std::log10(std::abs(eq.response(pt.frequency).ll));
  energy+=error*error;
 }
 const double heldOutRms=std::sqrt(energy/grid.size());
 CHECK(heldOutRms<.1);
 if(argc==2&&std::string_view(argv[1])=="--measure")std::cout<<"staggered-grid held-out RMS dB: "<<heldOutRms<<'\n';

}
{
 // Band power: a resonance between two grid points counts; the grid point reads the mean of all bins of its band.
 std::vector<double> grid;for(int k=0;k<64;++k)grid.push_back(20*std::pow(1000.,k/63.));
 MatchCapture flat(grid),peak(grid);std::vector<double> bins(1025,.001);CHECK(flat.addSpectrum(bins.data(),bins.size(),48000));
 const double df=24000./1024,between=std::sqrt(grid[55]*grid[56]);const auto bin=static_cast<std::size_t>(between/df)-2;bins[bin]=.1;
 CHECK(peak.addSpectrum(bins.data(),bins.size(),48000));const auto seen=flat.compare(peak);CHECK(seen);
 double rise=0;for(const auto& pt:*seen)rise=std::max(rise,pt.referenceDb-pt.sourceDb);
 CHECK(rise>10&&rise<30);
 // Two channels: the mean of their powers.
 std::vector<double> silent(1025,0.),one(1025,.001);MatchCapture right(grid);CHECK(right.addSpectrum(silent.data(),one.data(),one.size(),48000,.1));
 const auto half=flat.compare(right);CHECK(half&&std::abs((*half)[40].referenceDb-(*half)[40].sourceDb+10*std::log10(2.))<1e-9);
}
{
 // Gate: 20 dB under the mean level and under -70 dBFS do not count, in any order.
 MatchCapture g({500,1000,2000}),h({500,1000,2000});double loud[]={1,1,1},quiet[]={.01,.01,.01};
 CHECK(g.add(quiet,3,1e-8)&&!g.frames()&&!g.compare(g));
 CHECK(g.add(quiet,3,1e-4)&&g.frames()==1&&g.add(loud,3,.1)&&g.frames()==1);CHECK(h.add(loud,3,.1));
 const auto same=h.compare(g);CHECK(same&&std::abs((*same)[1].referenceDb-(*same)[1].sourceDb)<1e-12);
}
{
 // Limits: bands stay inside the range and the gains; the target is soft limited and fades out over a third of an octave.
 const MatchLimits l;
 CHECK(matchSoftLimit(5,l)==5&&matchSoftLimit(-5,l)==-5&&matchSoftLimit(100,l)<=12&&matchSoftLimit(100,l)>11.9&&matchSoftLimit(-100,l)>=-12&&matchSoftLimit(9,l)>6&&matchSoftLimit(9,l)<9);
 CHECK(matchRangeWeight(30,l)==1&&matchRangeWeight(16000,l)==1&&matchRangeWeight(16000*std::pow(2.,1./3),l)==0&&matchRangeWeight(30*std::pow(2.,-1./3),l)==0);
 std::vector<MatchPoint> wide;for(int k=0;k<64;++k){const double f=20*std::pow(1000.,k/63.);wide.push_back({f,0,f<80?30.:f>9000?-40.:0.});}
 const auto fit=matchEQ(48000,wide,8,1,[]{return false;},&l);CHECK(fit&&!fit->bands.empty());
 for(const auto& band:fit->bands)CHECK(band.frequency>=l.lowHz&&band.frequency<=l.highHz&&std::abs(band.gain)<=12);
 MatchLimits bad;bad.highHz=bad.lowHz;CHECK(!matchEQ(48000,wide,8,1,[]{return false;},&bad));
 CHECK(matchLevelOffset({{20,0,50},{100,0,3},{1000,0,3},{18000,0,50}},30,16000)==3);
}
MatchCapture source({500,1000,2000}),ref({500,1000,2000});double a[]={1,1,1},b[]={1,2,1};CHECK(!source.compare(ref));CHECK(source.add(a,3)&&ref.add(b,3));double invalid[]={1,-1,1};CHECK(!ref.add(invalid,3)&&ref.frames()==1);auto raw=source.compare(ref);CHECK(raw&&std::abs((*raw)[1].referenceDb-20*std::log10(2.))<1e-12);auto smooth=source.compare(ref,1);CHECK(smooth&&std::abs((*smooth)[1].referenceDb-20*std::log10(2.)/3)<1e-12);CHECK(ref.add(a,3));raw=source.compare(ref);CHECK(raw&&std::abs((*raw)[1].referenceDb-10*std::log10(2.5))<1e-12);ref.reset();CHECK(!source.compare(ref));
MatchCapture fftSource({500,1000,2000}),fftRef({500,1000,2000});double uniform[]={1,1,1},weighted[]={1,2,3};CHECK(fftSource.addSpectrum(uniform,3,4000)&&fftRef.addSpectrum(weighted,3,4000));auto fftMatch=fftSource.compare(fftRef);CHECK(fftMatch&&std::abs((*fftMatch)[0].referenceDb-10*std::log10(2.5))<1e-12&&std::abs((*fftMatch)[2].referenceDb-20*std::log10(3.))<1e-12);CHECK(!fftRef.addSpectrum(weighted,3,3999)&&fftRef.frames()==1);weighted[0]=NAN;CHECK(!fftRef.addSpectrum(weighted,3,4000)&&fftRef.frames()==1);
MatchCaptureSession session({500,1000,2000},4000);CHECK(!session.addFrame(1,uniform,3));CHECK(session.start(CaptureRole::Source)&&!session.start(CaptureRole::Reference));CHECK(session.addFrame(10,uniform,3)&&!session.addFrame(10,uniform,3)&&!session.compare());CHECK(session.stop());CHECK(session.start(CaptureRole::Reference));weighted[0]=1;CHECK(session.addFrame(10,weighted,3)&&session.stop());auto comparison=session.compare();CHECK(comparison&&std::abs((*comparison)[0].referenceDb-10*std::log10(2.5))<1e-12);CHECK(session.start(CaptureRole::Reference)&&!session.stop()&&!session.compare());
MatchCaptureSession files({750,1500,3000},48000);
for(unsigned bits:{16u,24u,32u}){
 std::istringstream input(wave(bits,2,48000,.2)),reference(wave(bits,2,48000,.2));
 CHECK(captureWav(files,CaptureRole::Source,input,0,256,128,WindowFunction::Rectangular));
 CHECK(captureWav(files,CaptureRole::Reference,reference,1,256,128,WindowFunction::Rectangular));
 auto points=files.compare();CHECK(points&&std::abs((*points)[1].referenceDb-(*points)[1].sourceDb-20*std::log10(2.))<.002);
 auto before=files.compare();auto truncated=wave(bits,2,48000,.1);truncated.pop_back();std::istringstream bad(truncated);CHECK(!captureWav(files,CaptureRole::Reference,bad,0,256,128));CHECK(files.compare()&&(*files.compare())[1].referenceDb==(*before)[1].referenceDb);
 std::istringstream wrongRate(wave(bits,1,44100,.1));CHECK(!captureWav(files,CaptureRole::Source,wrongRate,0,256,128));
 std::istringstream badChannel(wave(bits,1,48000,.1));CHECK(!captureWav(files,CaptureRole::Source,badChannel,1,256,128));
}
std::istringstream floatWav(wave(32,1,48000,.2,3)),resampledWav(wave(16,1,24000,.2));CHECK(captureWav(files,CaptureRole::Source,floatWav,0,256,128,WindowFunction::Rectangular));CHECK(captureWav(files,CaptureRole::Reference,resampledWav,0,256,128,WindowFunction::Rectangular,true));auto rates=files.compare();CHECK(rates&&std::abs((*rates)[1].referenceDb-(*rates)[1].sourceDb)<.15);
std::istringstream doubleWav(wave(64,1,48000,.2,3));CHECK(captureWav(files,CaptureRole::Reference,doubleWav,0,256,128,WindowFunction::Rectangular));CHECK(std::abs((*files.compare())[1].referenceDb-(*files.compare())[1].sourceDb)<1e-5);
std::vector<float> dc(1024,.25f),hf(1024);for(std::size_t i=0;i<hf.size();++i)hf[i]=static_cast<float>(std::cos(2*pi*.4*i));auto d=wav_detail::resample(dc,48000,24000),h=wav_detail::resample(hf,48000,24000);CHECK(d&&h&&d->size()==512);double sum=0;for(std::size_t i=64;i<448;++i){CHECK(std::abs((*d)[i]-.25)<1e-6);sum+=(*h)[i]*(*h)[i];}CHECK(std::sqrt(sum/384)<.005);
std::istringstream eight(wave(8,1,48000,.4));CHECK(captureWav(files,CaptureRole::Reference,eight,0,256,128,WindowFunction::Rectangular));
CHECK(files.start(CaptureRole::Source));std::istringstream active(wave(16,1,48000,.1));CHECK(!captureWav(files,CaptureRole::Source,active,0,256,128));CHECK(!files.stop());
return EXIT_SUCCESS;
}

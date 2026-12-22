#include <chrono>
#include <vector>
#include <limits>
#include <algorithm>
using Clock=std::chrono::steady_clock;
#include <RTAAnalyzer/RTAAnalyzer.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(int argc,char** argv){using namespace synthyboy::dsp;constexpr std::size_t N=4096;RTAAnalyzer r(N,48000,3,20,20000);CHECK(r.bands()>25);std::vector<double>p(N/2+1);p[100]=.25;CHECK(r.update(p.data(),p.size()));double sum=0;for(std::size_t i=0;i<r.bands();++i){sum+=r.meanSquare()[i];if(r.meanSquare()[i]>.1)CHECK(r.band(i).lowHz<100*48000./N&&r.band(i).highHz>100*48000./N);}CHECK(std::abs(sum-.25)<1e-12);std::fill(p.begin(),p.end(),0);CHECK(r.update(p.data(),p.size(),100,100));sum=0;for(std::size_t i=0;i<r.bands();++i)sum+=r.meanSquare()[i];CHECK(std::abs(sum-.25/std::exp(1.))<1e-12);CHECK(!r.update(p.data(),1));p[0]=-1;CHECK(!r.update(p.data(),p.size()));
 double worst=0;
 for(double fs:{44100.,48000.,96000.})for(unsigned bands=1;bands<=24;++bands){
  RTAAnalyzer bank(N,fs,bands,20,20000);
  const double df=fs/N;
  // Unit power per Hz integrated analytically over each clipped band.
  std::fill(p.begin(),p.end(),df);
  p.front()=p.back()=df*.5;
  CHECK(bank.update(p.data(),p.size()));
  double edge=20;
  for(std::size_t j=0;j<bank.bands();++j){
   const auto band=bank.band(j);
   CHECK(std::abs(band.lowHz-edge)<1e-9);
   if(j)CHECK(std::abs(bands*std::log2(band.centerHz/bank.band(j-1).centerHz)-1)<1e-10);
   edge=band.highHz;
   worst=std::max(worst,std::abs(bank.meanSquare()[j]-(edge-band.lowHz)));
  }
  CHECK(edge==20000.);
  std::fill(p.begin(),p.end(),0.);
  CHECK(bank.update(p.data(),p.size(),80*std::log(2.),80));
  for(std::size_t j=0;j<bank.bands();++j)
   CHECK(std::abs(bank.meanSquare()[j]-.5*(bank.band(j).highHz-bank.band(j).lowHz))<1e-9);
 }
 CHECK(worst<1e-9);
 if(argc==2&&std::string(argv[1])=="--bench"){
  std::cout<<worst<<'\n';
  std::fill(p.begin(),p.end(),1./N);
  for(int j=-64;j<200;++j){
   p[100]=(j&1)?.5:.25;
   const auto start=Clock::now();
   CHECK(r.update(p.data(),p.size(),512000./48000.,80));
   const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
   if(j>=0)std::cout<<elapsed<<" ";
  }
  CHECK(r.meanSquare()[0]>0.);
 }
 return EXIT_SUCCESS;}

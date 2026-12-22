#include <FlatTiltFilter/FlatTiltFilter.h>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;double maximumError=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double slope:{-6.,-3.,0.,3.,6.}){
  auto d=flatTilt(fs,1000,slope);CHECK(d);CHECK(std::abs(std::abs(d->response(2*pi*1000/fs))-1)<1e-8);
  for(int i=0;i<=100;++i){double f=100*std::pow(40.,i/100.);double actual=20*std::log10(std::abs(d->response(2*pi*f/fs)));maximumError=std::max(maximumError,std::abs(actual-slope*std::log2(f/1000)));CHECK(std::abs(actual-slope*std::log2(f/1000))<.3);}
  std::array<Biquad,powerLawPairs> f{};for(std::size_t i=0;i<d->count;++i)CHECK(f[i].configure(d->coefficients[i]));
  for(int i=0;i<48000;++i){double x=i==0?1:0;for(std::size_t j=0;j<d->count;++j)x=f[j].process(x);CHECK(std::isfinite(x));}
 }

 // Fit slope independently via centered least squares on log-spaced probes.
 double edge=0,fitError=0;
 for(double rate:{44100.,48000.,96000.,192000.}){
  const double lo=tilt_parameters::lowHz,hi=std::min(tilt_parameters::highHz,rate*tilt_parameters::highFraction);
  for(double pivot:{lo,100.,1000.,hi})for(int step=-12;step<=12;step++){
   const double m=step*.5;
   auto design=flatTilt(rate,pivot,m);CHECK(design);
   CHECK(std::abs(std::abs(design->response(2*pi*pivot/rate))-1)<1e-7);
   double xx=0,xy=0;
   for(int i=0;i<=256;i++){
    const double x=std::log2(hi/lo)*i/256, f=lo*std::exp2(x);
    const double db=20*std::log10(std::abs(design->response(2*pi*f/rate)));
    const double error=std::abs(db-m*std::log2(f/pivot));
    CHECK(std::isfinite(error));
    edge=std::max(edge,error);
    const double centered=x-.5*std::log2(hi/lo);
    xx+=centered*centered;xy+=centered*db;
   }
   fitError=std::max(fitError,std::abs(xy/xx-m));
  }
 }
 std::cout<<"band max dB "<<edge<<" fit dB/oct "<<fitError<<'\n';
 CHECK(edge<17.5 && fitError<.19);
 CHECK(!flatTilt(48000,24000,1));CHECK(!flatTilt(48000,1000,7));std::cout<<"maximum interior error dB: "<<maximumError<<'\n';return EXIT_SUCCESS;}

#include <FlatTiltFilter/FlatTiltFilter.h>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;double worst=0;
 for(double fs:{44100.,48000.,96000.,192000.})for(double pivot:{20.,100.,1000.,20000.})for(int step=-12;step<=12;++step){
  const double slope=step*.5;const auto d=flatTilt(fs,pivot,slope);CHECK(d);CHECK(d->count<=powerLawSections);
  double worstHere=0;
  for(int i=0;i<=200;++i){const double f=20*std::pow(1000,i/200.);worstHere=std::max(worstHere,std::abs(20*std::log10(std::abs(d->response(2*pi*f/fs)))-slope*std::log2(f/pivot)));}
  worst=std::max(worst,worstHere);
  if(pivot==1000){std::array<Biquad,powerLawSections> f{};for(std::size_t i=0;i<d->count;++i)CHECK(f[i].configure(d->coefficients[i]));
   for(int i=0;i<4800;++i){double x=i==0?1:0;for(std::size_t j=0;j<d->count;++j)x=f[j].process(x);CHECK(std::isfinite(x));}}
 }
 std::cout<<"distance dB from 20 Hz to 20 kHz "<<worst<<'\n';
 CHECK(worst<.3);
 CHECK(!flatTilt(48000,24000,1));CHECK(!flatTilt(48000,1000,7));return EXIT_SUCCESS;}

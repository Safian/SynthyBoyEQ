#include <SDKAdapter/BandBinding.h>
#include <cstdlib>
#include <limits>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
struct Sink {
 bool accepts=true; std::size_t slot=0;
 bool enqueueBand(std::size_t s,const synthyboy::dsp::BandConfig&) noexcept {slot=s;return accepts;}
};
int main(){
 using namespace synthyboy;
 using F=plugin::BandParameter;
 using B=mpc::BandBinding;
 dsp::BandConfig c;
 B::NormalizedBand values{};
 for(std::size_t i=0;i<values.size();++i)values[i]=static_cast<float>(*B::read(c,plugin::bandFields[i].field));
 auto decoded=B::decode(c,values);CHECK(decoded);CHECK(std::abs(decoded->frequency-c.frequency)<.001);
 for(auto field:{F::Frequency,F::Gain,F::Q})for(int i=0;i<=100;++i){
  auto next=B::edit(c,field,i/100.);CHECK(next);
  auto n=B::read(*next,field);CHECK(n&&std::abs(*n-i/100.)<1e-12);
 }
 for(auto field:{F::Type,F::Placement,F::Enabled}){
  int steps=field==F::Type?9:field==F::Placement?4:1;
  for(int i=0;i<=steps;++i){auto next=B::edit(c,field,double(i)/steps);CHECK(next);auto n=B::read(*next,field);CHECK(n&&std::abs(*n-double(i)/steps)<1e-12);}
 }
 CHECK(!B::edit(c,F::Gain,-1));
 CHECK(!B::edit(c,F::Gain,std::numeric_limits<double>::quiet_NaN()));
 CHECK(!B::edit(c,static_cast<F>(999),0));
 return EXIT_SUCCESS;
}

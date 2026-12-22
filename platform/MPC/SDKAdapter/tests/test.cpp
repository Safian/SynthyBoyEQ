#include <SDKAdapter/SelectedBand.h>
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
 for(std::size_t i=0;i<values.size();++i)values[i]=static_cast<float>(*B::read(c,plugin::bandFields[i].field,48000));
 auto decoded=B::decode(c,values,48000);CHECK(decoded);CHECK(std::abs(decoded->frequency-c.frequency)<.001);
 for(auto field:{F::Frequency,F::Gain,F::Q})for(int i=0;i<=100;++i){
  auto next=B::edit(c,field,i/100.,48000);CHECK(next);
  auto n=B::read(*next,field,48000);CHECK(n&&std::abs(*n-i/100.)<1e-12);
 }
 for(auto field:{F::Type,F::Placement,F::Enabled}){
  int steps=field==F::Type?9:field==F::Placement?4:1;
  for(int i=0;i<=steps;++i){auto next=B::edit(c,field,double(i)/steps,48000);CHECK(next);auto n=B::read(*next,field,48000);CHECK(n&&std::abs(*n-double(i)/steps)<1e-12);}
 }
 CHECK(!B::edit(c,F::Gain,-1,48000));
 CHECK(!B::edit(c,F::Gain,std::numeric_limits<double>::quiet_NaN(),48000));
 CHECK(!B::edit(c,static_cast<F>(999),0,48000));
 Sink sink;mpc::SelectedBand::Bank bank{};bank[7]=c;bank[8]=c;
 mpc::SelectedBand selection;
 CHECK(!selection.select(bank,6));CHECK(!selection.select(bank,bank.size()));
 CHECK(selection.select(bank,7));auto id=selection.target(bank,F::Gain);CHECK(id);
 sink.accepts=false;CHECK(!B::enqueue(sink,*id,bank,1,48000));CHECK(bank[7]->gain==0);
 sink.accepts=true;CHECK(selection.select(bank,8));
 CHECK(selection.editCaptured(sink,bank,*id,1,48000));CHECK(sink.slot==7);
 CHECK(bank[7]->gain==dsp::eq_parameters::gainMax);CHECK(bank[8]->gain==0);
 CHECK(selection.read(bank,F::Gain,48000)==.5);
 CHECK(!B::enqueue(sink,0,bank,0,48000));
 bank[7].reset();CHECK(!selection.editCaptured(sink,bank,*id,0,48000));
 bank[8].reset();selection.reconcile(bank);CHECK(!selection.target(bank,F::Q));
 bank[7]=c;bank[8]=c;
 return EXIT_SUCCESS;
}

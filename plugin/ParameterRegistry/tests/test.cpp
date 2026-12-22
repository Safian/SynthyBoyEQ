#include <ParameterRegistry/ParameterRegistry.h>
#include <iostream>
#include <thread>
#include <cstdlib>
#include <limits>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::plugin;
 SpscQueue<unsigned,4> q;unsigned out=0;CHECK(!q.tryPop(out));for(unsigned i=0;i<4;++i)CHECK(q.tryPush(i));CHECK(!q.tryPush(4));for(unsigned i=0;i<4;++i){CHECK(q.tryPop(out));CHECK(out==i);}CHECK(!q.tryPop(out));
 constexpr unsigned N=100000;std::thread writer([&]{for(unsigned i=0;i<N;++i)while(!q.tryPush(i))std::this_thread::yield();});bool ordered=true;for(unsigned i=0;i<N;++i){while(!q.tryPop(out))std::this_thread::yield();if(out!=i)ordered=false;}writer.join();CHECK(ordered);CHECK(!q.tryPop(out));
 for(std::size_t i=0;i<synthyboy::dsp::eq_parameters::capacity;++i)for(unsigned j=0;j<6;++j){auto p=static_cast<BandParameter>(j);auto id=ParameterRegistry::id(i,p);CHECK(id);auto d=ParameterRegistry::decode(*id);CHECK(d&&d->slot==i&&d->field==p);}
 CHECK(!ParameterRegistry::decode(0));CHECK(!ParameterRegistry::decode(0x1006));CHECK(!ParameterRegistry::id(24,BandParameter::Q));
 for(auto p:{BandParameter::Frequency,BandParameter::Gain,BandParameter::Q})for(int i=0;i<=100;++i){double n=i/100.;auto v=ParameterRegistry::fromNormalized(p,n,44100);CHECK(v);auto k=ParameterRegistry::toNormalized(p,*v,44100);CHECK(k&&std::abs(*k-n)<1e-12);}
 CHECK(*ParameterRegistry::fromNormalized(BandParameter::Frequency,1,44100)<22050);CHECK(!ParameterRegistry::fromNormalized(BandParameter::Frequency,1,10));CHECK(!ParameterRegistry::fromNormalized(BandParameter::Q,std::numeric_limits<double>::quiet_NaN(),48000));CHECK(q.canPush());for(unsigned i=0;i<4;++i){CHECK(q.canPush());CHECK(q.tryPush(i));}CHECK(!q.canPush());CHECK(q.tryPop(out)&&q.canPush());
return EXIT_SUCCESS;}

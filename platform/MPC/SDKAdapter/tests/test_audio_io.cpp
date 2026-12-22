#include <SDKAdapter/StereoAudioIO.h>
#include <array>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
struct Gain {
 bool process(float* l,float* r,std::size_t n)noexcept{
  for(std::size_t i=0;i<n;++i){l[i]*=2;r[i]*=3;}return true;
 }
};
int main(){
 using namespace synthyboy;
 mpc::StereoAudioIO io;
 CHECK(!io.prepare(0));CHECK(io.prepare(4));
 Gain gain;
 std::array<float,9> l{},r{},a{},b{};
 l.fill(.25f);r.fill(-.25f);
 const float* in[]={l.data(),r.data()};
 float* out[]={a.data(),b.data()};
 CHECK(io.process(gain,in,2,out,2,9));
 for(std::size_t i=0;i<9;++i){CHECK(a[i]==.5f);CHECK(b[i]==-.75f);CHECK(l[i]==.25f);CHECK(r[i]==-.25f);}
 float* swapped[]={r.data(),l.data()};
 CHECK(io.process(gain,in,2,swapped,2,9));
 CHECK(r[8]==.5f&&l[8]==-.75f);
 float* inplace[]={l.data(),r.data()};
 CHECK(io.process(gain,in,2,inplace,2,9));
 CHECK(l[8]==-1.5f&&r[8]==1.5f);
 float* same[]={a.data(),a.data()};
 CHECK(!io.process(gain,in,2,same,2,9));
 float* partial[]={l.data()+1,b.data()};
 CHECK(!io.process(gain,in,2,partial,2,8));
 CHECK(!io.process(gain,in,1,out,2,9));
 CHECK(!io.process(gain,in,2,out,2,-1));
 CHECK(io.process(gain,nullptr,2,nullptr,2,0));
 plugin::PresetManager manager(48000);
 l.fill(.125f);r.fill(-.25f);
 CHECK(io.process(manager,in,2,out,2,9));
 for(std::size_t i=0;i<9;++i){CHECK(std::abs(a[i]-l[i])<1e-6f);CHECK(std::abs(b[i]-r[i])<1e-6f);}
 auto bands=manager.state().bands;
 bands[0]=dsp::BandConfig{};
 bands[0]->gain=3;
 CHECK(manager.commitLiveStatic(bands,manager.state().output));
 CHECK(manager.resetDirectAudioQuiescent());
 CHECK(manager.replayDirectState());
 CHECK(io.process(manager,in,2,out,2,9));
 CHECK(manager.state().bands[0]->gain==3);
 CHECK(manager.undoLiveStatic());
 CHECK(!manager.state().bands[0]);
 return EXIT_SUCCESS;
}

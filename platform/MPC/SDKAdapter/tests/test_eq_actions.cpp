#include <SDKAdapter/EQActions.h>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){
 using namespace synthyboy;
 using A=mpc::EQActions;
 plugin::PresetManager m(48000);
 dsp::BandConfig cut;cut.type=dsp::FilterType::LowCut;
 auto slot=A::add(m,48000,cut,true);CHECK(slot);
 CHECK(A::mode(m,*slot)==A::CutMode::LegacyQ);
 CHECK(!A::slope(m,*slot));
 CHECK(A::setSlope(m,*slot,24,true));
 CHECK(A::slope(m,*slot)==24.);
 CHECK(!A::setSlope(m,*slot,25,true));
 CHECK(!A::setMode(m,*slot,A::CutMode::Brickwall,true));
 CHECK(A::setMode(m,*slot,A::CutMode::LegacyQ,true));
 CHECK(!A::slope(m,*slot));
 auto copy=A::duplicate(m,48000,*slot,true);CHECK(copy&&*copy!=*slot);
 CHECK(A::solo(m,*copy,true));CHECK(A::solo(m,*copy,false));
 CHECK(A::erase(m,48000,*copy,true));
 CHECK(!m.state().bands[*copy]);CHECK(!A::erase(m,48000,*copy,true));
 CHECK(m.undo());CHECK(m.state().bands[*copy]);
 auto bell=A::add(m,48000,{},true);CHECK(bell);
 CHECK(!A::setSlope(m,*bell,12,true));
 CHECK(!A::setMode(m,*bell,A::CutMode::Butterworth,true));
 // Numeric entry: one transaction on the focused band; invalid input changes nothing.
 {using NF=dsp::NumericField;dsp::BandSelection focus;
  CHECK(!A::enter(m,48000,focus,NF::Gain,"3",true)); // nothing focused
  CHECK(focus.select(m.state().bands,*bell));
  CHECK(A::enter(m,48000,focus,NF::Frequency,"2,5k",true));CHECK(m.state().bands[*bell]->frequency==2500);
  CHECK(A::enter(m,48000,focus,NF::Gain,"-4 dB",true));CHECK(m.state().bands[*bell]->gain==-4);
  CHECK(!A::enter(m,48000,focus,NF::Frequency,"999999",true));CHECK(m.state().bands[*bell]->frequency==2500);
  CHECK(!A::enter(m,48000,focus,NF::Q,"1k",true));
  CHECK(m.undo());CHECK(m.state().bands[*bell]->gain==0&&m.state().bands[*bell]->frequency==2500);
  auto withDyn=m.state();dsp::DynamicConfig dyn;withDyn.dynamics[*bell]=dyn;CHECK(m.commit(withDyn));
  CHECK(A::enter(m,48000,*bell,NF::Frequency,3000,true));
  CHECK(m.state().bands[*bell]->frequency==3000&&m.state().dynamics[*bell]->frequency==3000);}
 return EXIT_SUCCESS;
}

#include <LoudnessMeter/LoudnessMeter.h>
#include <iostream>
#include <cstdlib>
#include <vector>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;
 for(double fs:{44100.,48000.,96000.,192000.}){LoudnessMeter m(fs);CHECK(!m.integrated());for(int i=0;i<2*fs;++i)CHECK(m.process(static_cast<float>(std::sin(2*pi*997*i/fs)),0));auto v=m.integrated();CHECK(v&&std::abs(*v+3.01)<.04);CHECK(m.blocks()==17);CHECK(m.momentary());m.reset();for(int i=0;i<fs;++i)CHECK(m.process(0,0));CHECK(!m.integrated());m.reset();for(int i=0;i<2*fs;++i){float x=.1f*std::sin(2*pi*997*i/fs);CHECK(m.process(x,x));}v=m.integrated();CHECK(v&&std::abs(*v+20)<.04);}
 LoudnessMeter m(48000);for(int i=0;i<19200;++i)CHECK(m.process(.1f,.1f));CHECK(m.blocks()==1&&m.newBlock()&&m.integrated());CHECK(!m.process(NAN,0)&&!m.validCapture()&&!m.integrated());
 // A capture longer than ten minutes (6000 blocks) still reads, and the histogram agrees with the exact two-pass gate on the same blocks.
 {
  LoudnessMeter longer(8000);std::vector<double> exact;std::uint32_t seed=1;double amp=0;
  for(std::size_t i=0;i<8000u*660u;++i){
   if(i%4000==0){seed=seed*1664525u+1013904223u;amp=std::pow(10.,-double(seed>>24)/64.);}   // 0 to -80 dB, a new level every half second
   const float x=float(amp*std::sin(2*pi*997*double(i%8000)/8000));CHECK(longer.process(x,x));if(longer.newBlock())exact.push_back(longer.blockEnergy());
  }
  CHECK(exact.size()>6000);
  const double absolute=std::pow(10.,(-70+.691)/10);double sum=0;std::size_t n=0;for(double e:exact)if(e>absolute){sum+=e;++n;}
  const double threshold=std::max(absolute,sum/n*.1);sum=0;n=0;for(double e:exact)if(e>threshold){sum+=e;++n;}
  const auto v=longer.integrated();CHECK(v&&std::abs(*v-loudnessDb(sum/n))<.1);
 }
 // Independent FFmpeg ebur128 reference, 48 kHz dual mono.
 LoudnessMeter meter(48000);
 for(int i=0;i<19199;++i)CHECK(meter.process(.5f,.5f));
 CHECK(!meter.blocks()&&!meter.momentary()&&!meter.integrated());
 meter.reset();
 for(double amp:{0.,.00001,.0001,.001,.1}){
  for(int i=0;i<48000;++i){
   const float tone=float(amp*std::sin(2*pi*1000*i/48000));
   CHECK(meter.process(tone,tone));
  }
  auto reading=meter.integrated();
  if(amp<.001)CHECK(!reading);
  else CHECK(reading&&std::abs(*reading-20*std::log10(amp))<.06);
  meter.reset();CHECK(!meter.integrated()&&!meter.momentary()&&!meter.blocks());
 }
 const double levels[]={.00001,.001,.1,.005};
 for(int i=0;i<192000;++i){
  const float tone=float(levels[i/48000]*std::sin(2*pi*1000*i/48000));
  CHECK(meter.process(tone,tone));
 }
 const auto gated=meter.integrated();
 CHECK(meter.blocks()==37&&gated&&std::abs(*gated+21.1)<.06);
return EXIT_SUCCESS;}

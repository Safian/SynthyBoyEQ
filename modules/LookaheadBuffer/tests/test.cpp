#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <LookaheadBuffer/LookaheadBuffer.h>
using namespace synthyboy::dsp;
int main(){
LookaheadBuffer b(3);CHECK(b.latency()==3);CHECK(b.process(1)==0);CHECK(b.process(2)==0);CHECK(b.process(3)==0);CHECK(b.process(4)==1);CHECK(b.process(5)==2);b.reset();CHECK(b.process(9)==0);LookaheadBuffer z(0);CHECK(z.process(.5)==.5);

 // Absolute sample index reference, independent of circular addressing.
 for(std::size_t delay:{0u,1u,2u,3u,63u,64u,65u,127u,128u,129u,2048u,4093u}){
  LookaheadBuffer line(delay);
  for(unsigned epoch=1;epoch<=3;++epoch){
   line.reset();
   const auto sample=[epoch](std::size_t n){return (n%2?-1.:1.)*(epoch*100000+n);};
   for(std::size_t n=0;n<delay*9+137;++n){
    CHECK(line.latency()==delay);
    CHECK(line.process(sample(n))==(n<delay?0.:sample(n-delay)));
   }
  }
  // The control owner changes capacity by replacing the stopped line.
  line=LookaheadBuffer(1);
  CHECK(line.latency()==1&&line.process(-2.)==0&&line.process(3.)==-2.);
  line=LookaheadBuffer(0);
  CHECK(line.latency()==0&&line.process(-.625)==-.625);
  CHECK(std::signbit(line.process(-0.)));
 }
return EXIT_SUCCESS;
}

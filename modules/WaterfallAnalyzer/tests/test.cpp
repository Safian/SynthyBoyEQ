#include <WaterfallAnalyzer/WaterfallAnalyzer.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;SpectrogramAnalyzer h(3,3);double a[3]={1,.1,0};CHECK(h.push(a,3,48000));CHECK(h.push(a,3,96000));WaterfallSlice s;float out[3];CHECK(waterfallSlice(h,1,96000,48000,6,out,3,s));CHECK(s.ageSeconds==1&&s.sampleEnd==48000&&out[0]==-6&&out[1]==-26&&out[2]==-300);CHECK(!waterfallSlice(h,2,96000,48000,6,out,3,s));CHECK(!waterfallSlice(h,0,0,48000,6,out,3,s));
 for(unsigned rate:{44100u,48000u,96000u})for(unsigned stride=1;stride<=8;++stride){
  h.clear();
  CHECK(!waterfallSlice(h,0,0,rate,0,out,3,s));
  const std::uint64_t base=1ULL<<34,hop=stride*512;
  for(unsigned step:{0u,1u,2u,5u})CHECK(h.push(a,3,base+step*hop));
  for(unsigned age=0;age<3;++age){
   const unsigned steps[]={0,3,4};
   const double seconds=steps[age]*double(hop)/rate;
   for(double decay:{0.,12.,60.}){
    CHECK(waterfallSlice(h,age,base+5*hop,rate,decay,out,3,s));
    CHECK(s.ageSeconds==seconds&&std::abs(out[1]+20+decay*seconds)<2e-6&&out[2]==-300);
   }
  }
  CHECK(waterfallSlice(h,2,base+rate*10,rate,60,out,3,s)&&out[0]==-300);
  CHECK(waterfallSlice(h,2,base+rate*10,rate,0,out,3,s)&&out[0]==0);
 }
 return EXIT_SUCCESS;
}

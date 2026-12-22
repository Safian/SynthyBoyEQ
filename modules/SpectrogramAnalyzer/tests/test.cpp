#include <SpectrogramAnalyzer/SpectrogramAnalyzer.h>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){using namespace synthyboy::dsp;SpectrogramAnalyzer s(3,3);double a[3]={1,.1,0};float b[3];std::uint64_t t=0;for(unsigned i=1;i<=5;++i){a[0]=i;CHECK(s.push(a,3,i*256));}CHECK(s.frames()==3);CHECK(s.copyFrame(0,b,3,t)&&t==1280);CHECK(std::abs(b[0]-20*std::log10(5.))<1e-5&&b[1]==-20&&b[2]==-300);CHECK(s.copyFrame(2,b,3,t)&&t==768);CHECK(!s.copyFrame(3,b,3,t));CHECK(!s.push(a,3,1280));s.freeze(true);CHECK(s.push(a,3,1536));CHECK(s.copyFrame(0,b,3,t)&&t==1280);s.freeze(false);CHECK(s.push(a,3,1792));CHECK(s.copyFrame(0,b,3,t)&&t==1792);s.clear();CHECK(s.frames()==0);
 for(unsigned stride=1;stride<=8;++stride){
  s.clear();
  const std::uint64_t base=1ULL<<34,hop=stride*512;
  for(unsigned step:{0u,1u,3u,4u,9u}){
   a[0]=std::pow(10.,-double(step)/20.);
   CHECK(s.push(a,3,base+step*hop));
  }
  CHECK(!s.push(a,3,base+7*hop));
  for(unsigned age=0;age<3;++age){
   const unsigned steps[]={9,4,3};
   CHECK(s.copyFrame(age,b,3,t));
   CHECK(t==base+steps[age]*hop&&std::abs(b[0]+double(steps[age]))<1e-5);
  }
 }
 return EXIT_SUCCESS;
}

#include <chrono>
#include <thread>
#include <atomic>
#include <algorithm>
#include <limits>
#include <string>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <InstanceManagement/InstanceManagement.h>
using namespace synthyboy::dsp;
int main(int argc,char** argv){
InstanceManagement r;auto a=r.open("A"),b=r.open("B");CHECK(a&&b&&*a!=*b);CHECK(r.publish(*a,1,48000,{-20,-30}));CHECK(r.publish(*b,1,48000,{-25,-25}));CHECK(!r.publish(*a,1,48000,{-10,-10}));auto s=r.snapshot();CHECK(s.size()==2);auto d=spectrumDifference(s[0],s[1]);CHECK(d&&(*d)[0]==5&&(*d)[1]==-5);CHECK(r.close(*a));auto c=r.open("C");CHECK(c&&*c!=*a);CHECK(!r.publish(*a,2,48000,{-1,-2}));CHECK(r.snapshot().size()==2);CHECK(!r.close(*a));

for(int i=0;i<30;++i){CHECK(r.open("extra"));}CHECK(!r.open("overflow"));CHECK(!r.publish(*b,2,48000,{0,std::numeric_limits<double>::quiet_NaN()}));CHECK(r.snapshot().size()==32);
// One persistent stream and a temporary stream repeatedly sharing a registry.
// Every odd and even sequence has a distinct sample rate and a checkable payload.
InstanceManagement registry;
auto stable=registry.open("stable");CHECK(stable);
std::atomic<int> ready{0};
std::atomic<bool> failed{false};
auto barrier=[&]{++ready;while(ready.load()<3)std::this_thread::yield();};
auto publish=[&](std::uint64_t id,int seq){
 const double v=seq%251;
 return registry.publish(id,seq,seq%2?48000:44100,{v,-v});
};
std::thread writer([&]{
 barrier();
 for(int i=1;i<=4096;++i)if(!publish(*stable,i))failed=true;
});
std::thread churn([&]{
 barrier();
 for(int i=1;i<=2048;++i){
  auto id=registry.open("temporary");
  if(!id||*id!=std::uint64_t(i+1)||!publish(*id,i)||!registry.close(*id)||publish(*id,i+1))failed=true;
 }
});
barrier();
std::uint64_t last=0;
for(int i=0;i<4096;++i){
 auto snap=registry.snapshot();
 if(snap.empty()||snap.size()>2||snap[0].id!=*stable||snap[0].sequence<last){failed=true;break;}
 last=snap[0].sequence;
 for(const auto& item:snap){
  const double v=item.sequence%251;
  if(!item.sequence){if(item.sampleRate!=0||!item.binsDb.empty())failed=true;}
  else if(item.sampleRate!=(item.sequence%2?48000:44100)||item.binsDb.size()!=2||
          item.binsDb[0]!=v||item.binsDb[1]!=-v)failed=true;
 }
}
writer.join();churn.join();
CHECK(!failed);
auto retained=registry.snapshot();
CHECK(registry.close(*stable)&&registry.snapshot().empty());
CHECK(retained.size()==1&&retained[0].sequence==4096&&retained[0].binsDb[0]==4096%251);
CHECK(!spectrumDifference(s[0],retained[0]));
auto altered=s[0];altered.binsDb.push_back(1);CHECK(!spectrumDifference(s[0],altered));
if(argc==2&&std::string(argv[1])=="--measure"){
 std::cerr<<sizeof(registry)<<'\n';
 auto id=registry.open("probe");CHECK(id);
 std::vector<double> bins(1025,-42.);
 int seq=1;
 for(int k=-32;k<256;++k){
  auto t=std::chrono::steady_clock::now();
  for(int j=0;j<64;++j)if(!registry.publish(*id,seq++,48000,bins)||registry.snapshot().size()!=1)return EXIT_FAILURE;
  auto elapsed=std::chrono::steady_clock::now()-t;
  if(k>=0)std::cout<<std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()<<'\n';
 }
 CHECK(registry.close(*id));
}
return EXIT_SUCCESS;
}

#include <Goniometer/Goniometer.h>
#include <iostream>
#include <cstdlib>
#include <limits>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)

int main(){
 using namespace synthyboy::dsp;
 constexpr int n=127;
 float l[n],r[n];
 GoniometerPoint out[n+1];
 CHECK(!goniometerPoints(nullptr,r,n,out,n));
 CHECK(!goniometerPoints(l,nullptr,n,out,n));
 CHECK(!goniometerPoints(l,r,n,nullptr,n));
 CHECK(!goniometerPoints(l,r,0,out,n));
 for(int mode=0;mode<4;++mode){
  for(int i=0;i<n;++i){
   l[i]=mode==0?0.f:(i-63)/16.f;
   r[i]=mode==3?((i*37)%127-63)/16.f:(mode==2?-l[i]:l[i]);
  }
  for(int cap=0;cap<=n+1;++cap){
   const int count=std::min(n,cap);
   out[count]={99,99};
   CHECK(goniometerPoints(l,r,n,out,cap)==std::size_t(count));
   CHECK(out[count].side==99&&out[count].mid==99);
   for(int k=0;k<count;++k){
    const int i=count==1?n-1:k*(n-1)/(count-1);
    // Exact dyadic vectors, including out-of-display-range samples.
    CHECK(out[k].mid+out[k].side==l[i]&&out[k].mid-out[k].side==r[i]);
   }
  }
 }
 l[0]=std::numeric_limits<float>::quiet_NaN();
 r[1]=std::numeric_limits<float>::infinity();
 CHECK(goniometerPoints(l,r,2,out,2)==2);
 for(int i=0;i<2;++i)CHECK(out[i].side==0&&out[i].mid==0);
 return EXIT_SUCCESS;
}

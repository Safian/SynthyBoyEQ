#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <Dither/Dither.h>
using namespace synthyboy::dsp;
int main(){
Dither a(42),b(42);CHECK(a.process(.123)==.123);CHECK(a.configure(16)&&b.configure(16));CHECK(!a.configure(8));double mean=0;for(int i=0;i<100000;++i){double x=a.process(0);CHECK(x==b.process(0));CHECK(std::round(x*32768)==x*32768);mean+=x;}CHECK(std::abs(mean/100000)<2e-7);CHECK(a.process(3)<=32767./32768);CHECK(a.process(-3)>=-1);CHECK(a.configure(24));double x=a.process(.123);CHECK(std::round(x*8388608)==x*8388608);

 // At silence, rounding a unit triangular deviate yields masses
 // (1/8, 3/4, 1/8). For interior signals the total error has variance 1/4 LSB².
 for(int bits:{16,24}){
  constexpr int count=262144;
  const double scale=std::ldexp(1.,bits-1);
  Dither left(1),right(2),reference(1);
  CHECK(left.configure(bits)&&right.configure(bits)&&reference.configure(bits));
  for(double x:{0.,.25/scale,-.5/scale,.12345}){
   double sum[2]={},power[2]={},cross=0;
   int bins[2][3]={};
   for(int i=0;i<count;++i){
    const double sample[2]={left.process(x),right.process(x)};
    CHECK(sample[0]==reference.process(x));
    for(int ch=0;ch<2;++ch){
     const double q=sample[ch]*scale;
     CHECK(std::round(q)==q&&q>=-scale&&q<scale);
     const double e=q-x*scale;
     sum[ch]+=e;power[ch]+=e*e;
     if(x==0){CHECK(q>=-1&&q<=1);++bins[ch][1+int(q)];}
    }
    cross+=(sample[0]-x)*(sample[1]-x)*scale*scale;
   }
   for(int ch=0;ch<2;++ch){
    CHECK(std::abs(sum[ch]/count)<.005);
    CHECK(std::abs(power[ch]/count-.25)<.005);
    if(x==0)for(int k=0;k<3;++k)CHECK(std::abs(double(bins[ch][k])/count-(k==1?.75:.125))<.005);
   }
   CHECK(std::abs(cross/count)<.003);
   CHECK(left.configure(0)&&left.process(x)==x&&left.process(-1.25)==-1.25);
   CHECK(left.configure(bits)&&left.process(.123)==reference.process(.123));
  }
  CHECK(left.process(NAN)==0&&left.process(INFINITY)==0);
 }
return EXIT_SUCCESS;
}

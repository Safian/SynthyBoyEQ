# Stereo host measurements

2026-12-20, production headers from a8ae74e, Darwin 27.3.0 arm64 T6050, Apple clang 21.0.0. The independent module tests passed in standalone Release builds. These measurements cover the native kernels on the Mac. Device clock, cycles, GPU frame time and underruns require the separate MPC performance run.

Each [raw row](../benchmarks/results/stereo-host.csv) contains 256 timed batches in nanoseconds after 32 warmup batches. Each batch executes 64 consecutive stereo blocks of 128 samples at a nominal 48 kHz. The input repeats two distinct tones. The balance and width parameters change once a block, while routing and scope are fixed. The compiler barriers keep the output writes observable. Timing includes loop and buffer access costs.

| Kernel | Median ns/block | p99 ns/block | Highest ns/block |
|---|---:|---:|---:|
| Balance plus channel multiplication | 37.11 | 40.38 | 41.02 |
| Width and M/S gains | 52.08 | 54.03 | 54.05 |
| Routed biquad on Side | 1040.37 | 1207.03 | 1233.08 |
| Goniometer, 128 points | 117.19 | 145.84 | 196.61 |

Values are per-batch means divided out to one block, p99 by nearest rank. Individual block spikes may be higher. No heap allocations in the kernels. RoutedBiquad uses 120 bytes of persistent state on this ABI. Other kernels are stateless. The scope uses a 1024-byte caller output here. No buffering latency is added by the transforms or routing. The IIR has frequency-dependent phase.

## Reproduction

Save the C++ block below as /tmp/stereo-bench.cpp and run from the repository root. This is a joint host measurement using four public APIs, outside the dependency graph of each individual library.

```sh
cmake -S modules/StereoWidth -B /tmp/stereo-width-config
clang++ -std=c++17 -O3 -DNDEBUG -Imodules/StereoBalance/include -Imodules/StereoWidth/include -I/tmp/stereo-width-config/generated -Imodules/StereoProcessing/include -Imodules/Goniometer/include -Imodules/Biquad/include /tmp/stereo-bench.cpp -o /tmp/stereo-bench
/tmp/stereo-bench > /tmp/stereo-host.csv
```

```cpp
#include <StereoBalance/StereoBalance.h>
#include <StereoWidth/StereoWidth.h>
#include <Goniometer/Goniometer.h>
#include <chrono>
#include <iostream>
using namespace synthyboy::dsp;
using Clock=std::chrono::steady_clock;
constexpr int N=128;
float l[N],r[N];
double a[N],b[N];
GoniometerPoint p[N];
RoutedBiquad filter;
template<class F> void measure(const char* label,F block){
 std::cout<<label;
 for(int k=-32;k<256;++k){
  auto t=Clock::now();
  for(int j=0;j<64;++j){
   asm volatile("" ::: "memory");
   block(j);
   asm volatile("" ::: "memory");
  }
  auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-t).count();
  if(k>=0)std::cout<<','<<ns;
 }
 std::cout<<'\n';
}
int main(){
 for(int i=0;i<N;++i){l[i]=std::sin(.3*i);r[i]=std::cos(.47*i);}
 if(!filter.configure({.5,.25,0,-.25,0},Placement::Side))return 1;
 std::cerr<<sizeof(filter)<<'\n';
 measure("balance",[] (int j){auto g=stereoBalance(j/32.-1).value();
  for(int i=0;i<N;++i){a[i]=l[i]*g.left;b[i]=r[i]*g.right;}});
 measure("width",[] (int j){for(int i=0;i<N;++i){
  auto y=stereoTransform(l[i],r[i],j*3.,1.5,.75);a[i]=y.left;b[i]=y.right;}});
 measure("routing",[] (int){for(int i=0;i<N;++i){
  a[i]=l[i];b[i]=r[i];filter.process(a[i],b[i]);}});
 measure("scope",[] (int){goniometerPoints(l,r,N,p,N);});
}
```

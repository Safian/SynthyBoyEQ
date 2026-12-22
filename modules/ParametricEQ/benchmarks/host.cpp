#include <ParametricEQ/ParametricEQ.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>
using namespace synthyboy::dsp;
int main() {
    constexpr int blockSize=256, iterations=4000;
    std::array<double,blockSize> input{}, l{}, r{};
    for (int i=0;i<blockSize;++i) input[i]=.01*std::sin(2*pi*1000*i/48000);
    volatile double sink=0;
    std::cout << "bands,frames,blocks,median_us,p99_us,max_us\n";
    for (int count: {1,8,24}) {
        ParametricEQ eq;
        if (!eq.prepare(48000)) return 1;
        for (int b=0;b<count;++b) {
            BandConfig x;
            x.frequency=50*std::pow(300.,b/23.);
            x.gain=b%2? -3:3;
            x.q=1.2;
            if(!eq.configure(b,x))return 2;
        }
        std::vector<double> times;times.reserve(iterations);
        for (int i=-1000;i<iterations;++i) {
            l=input;r=input;
            auto start=std::chrono::steady_clock::now();
            for(int j=0;j<blockSize;++j)eq.process(l[j],r[j]);
            auto end=std::chrono::steady_clock::now();
            sink+=l[i<0?0:i%blockSize];
            if(i>=0)times.push_back(std::chrono::duration<double,std::micro>(end-start).count());
        }
        std::sort(times.begin(),times.end());
        std::cout<<count<<','<<blockSize<<','<<iterations<<','<<times[iterations/2]<<','<<times[(iterations*99)/100]<<','<<times.back()<<'\n';
    }
    return std::isfinite(sink)?0:3;
}

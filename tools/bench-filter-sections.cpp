// Build from repository root with clang++ -O3 -std=c++17 tools/bench-filter-sections.cpp -o /tmp/sections
// and the include flags printed in the module benchmarks. stdout holds raw block times.
#if defined(CORE_SECTIONS)
#include <FlatTiltFilter/FlatTiltFilter.h>
#elif defined(GAIN_SECTIONS)
#include <BellFilter/BellFilter.h>
#include <TiltShelfFilter/TiltShelfFilter.h>
#else
#include <AllPassFilter/AllPassFilter.h>
#include <BandPassFilter/BandPassFilter.h>
#include <HighCutFilter/HighCutFilter.h>
#include <LowCutFilter/LowCutFilter.h>
#include <NotchFilter/NotchFilter.h>
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <iostream>

using namespace synthyboy::dsp;
using Clock = std::chrono::steady_clock;

// Independent direct-form I recurrence for the same coefficient set.
// Retain finite-input guards and a tiny-state flush in both timed paths.
struct DirectFormI {
    BiquadCoefficients c;
    double x1{}, x2{}, y1{}, y2{};
    double process(double x) {
        const double y=c.b0*x+c.b1*x1+c.b2*x2-c.a1*y1-c.a2*y2;
        if (!std::isfinite(x) || !std::isfinite(y)) {
            x1=x2=y1=y2=0;
            return 0;
        }
        x2=x1;
        x1=std::abs(x)<1e-300 ? 0 : x;
        y2=y1;
        y1=std::abs(y)<1e-300 ? 0 : y;
        return y;
    }
};

template<class Filter>
static void measure(const char* name, const char* method, Filter section) {
    std::array<double,128> input{};
    for (size_t i=0;i<input.size();++i) input[i]=.5*std::sin(2*pi*3*i/input.size());
    std::array<long long,1000> times{};
    double sum=0;
    for (int i=-128;i<int(times.size());++i) {
        const auto start=Clock::now();
        for (auto sample:input) sum+=section.process(sample);
        if (i>=0) times[i]=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
    }
    std::cout<<name<<','<<method;
    for (auto t:times) std::cout<<','<<t;
    std::cout<<'\n';
    std::sort(times.begin(),times.end());
    std::cerr<<name<<' '<<method<<" ns median/p99/max "<<times[499]<<' '<<times[989]<<' '<<times.back()
             <<" state bytes "<<sizeof(section)<<" checksum "<<sum<<'\n';
}
template<class T>
struct Pair {
    T low,high;
    double process(double x) { return high.process(low.process(x)); }
};

template<class Production,class Reference>
static void compare(const char* name, Production original, Reference reference) {
    auto section=original;
    auto other=reference;
    double peak=0;
    std::uint32_t seed=1;
    for (int i=0;i<65536;i++) {
        seed=1664525u*seed+1013904223u;
        const double x=i<32768 ? seed/4294967296.-.5 : 0.;
        const double error=std::abs(section.process(x)-other.process(x));
        if (!(error<1e-9)) std::abort();
        peak=std::max(peak,error);
    }
    std::cerr<<name<<" peak "<<peak<<'\n';
    measure(name,"TDF2",original);
    measure(name,"DF1",reference);
}

static Biquad configured(BiquadCoefficients c) {
    Biquad filter;
    if (!filter.configure(c)) std::abort();
    return filter;
}
static void compare(const char* name, BiquadCoefficients c) {
    compare(name,configured(c),DirectFormI{c});
}
template<class T>
struct Cascade {
    std::array<T,4> sections;
    double process(double x) {
        for(auto& stage:sections) x=stage.process(x);
        return x;
    }
};

int main() {
#if defined(CORE_SECTIONS)
    compare("Biquad",{.1,.2,.1,-.7,.2});
    const auto t=flatTilt(48000,1000,3).value();
    Cascade<Biquad> production{};
    Cascade<DirectFormI> reference{};
    if (t.count!=production.sections.size()) std::abort();
    for(size_t i=0;i<t.count;++i){
        production.sections[i]=configured(t.coefficients[i]);
        reference.sections[i].c=t.coefficients[i];
    }
    compare("FlatTiltFilter",production,reference);
#elif defined(GAIN_SECTIONS)
    compare("BellFilter",bell(48000,1000,.707,12).value());
    compare("HighShelfFilter",highShelf(48000,18000,.707,12).value());
    compare("LowShelfFilter",lowShelf(48000,80,.707,12).value());
    const auto t=tiltShelf(48000,1000,.707,12).value();
    compare("TiltShelfFilter",Pair<Biquad>{configured(t[0]),configured(t[1])},
            Pair<DirectFormI>{{t[0]},{t[1]}});
#else
    compare("AllPassFilter",allPass(48000,1000,.707).value());
    compare("BandPassFilter",bandPass(48000,1000,.707).value());
    compare("NotchFilter",notch(48000,1000,20).value());
    compare("LowCutFilter",lowCut(48000,20,.707).value());
    compare("HighCutFilter",highCut(48000,20000,.707).value());
#endif
}

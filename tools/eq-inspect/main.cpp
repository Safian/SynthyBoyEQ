#include <EQEngine/EQEngine.h>
#include <iostream>
#include <iomanip>
#include <cmath>
int main(){using namespace synthyboy;plugin::EQEngine e;if(!e.prepare(48000))return 1;dsp::BandConfig b;b.type=dsp::FilterType::Bell;b.frequency=100;b.gain=4.5;b.q=1.2;if(!e.bands().configure(0,b))return 1;b.frequency=500;b.gain=-3;b.q=2;if(!e.bands().configure(1,b))return 1;b.type=dsp::FilterType::HighShelf;b.frequency=10000;b.gain=3;b.q=.707;if(!e.bands().configure(2,b))return 1;std::cout<<"frequency_hz,ll_db,rr_db\n"<<std::setprecision(12);for(int i=0;i<=1000;++i){double f=20*std::pow(1000.,i/1000.);auto h=e.bands().response(f);std::cout<<f<<','<<20*std::log10(std::abs(h.ll))<<','<<20*std::log10(std::abs(h.rr))<<'\n';}}

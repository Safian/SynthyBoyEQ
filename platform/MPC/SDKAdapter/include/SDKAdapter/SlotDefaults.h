#pragma once
// Factory band of every slot: a bypassed band at a logical place with the logical filter type, so the 24 slots read as a
// ready-made EQ from low to high (agent recommendation): 1 low cut, 2 low shelf, 3..22 bells in about third-octave steps,
// 23 high shelf, 24 high cut. All are bypassed (the sound is untouched); the first touch of a band switches it on.
#include <ParametricEQ/ParametricEQ.h>
#include <cmath>
namespace synthyboy::mpc {
inline dsp::BandConfig slotDefaultBand(std::size_t slot) noexcept {
 dsp::BandConfig b;b.enabled=false;
 constexpr std::size_t last=dsp::eq_parameters::capacity-1;
 if(slot==0){b.type=dsp::FilterType::LowCut;b.frequency=30;}
 else if(slot==1){b.type=dsp::FilterType::LowShelf;b.frequency=90;}
 else if(slot==last-1){b.type=dsp::FilterType::HighShelf;b.frequency=12000;}
 else if(slot==last){b.type=dsp::FilterType::HighCut;b.frequency=18000;}
 else{   // bells 3 .. 22: 130 Hz .. 11 kHz, equal ratio
  const double t=double(slot-2)/double(last-4);
  b.frequency=130*std::pow(11000./130,t);
 }
 return b;
}
}

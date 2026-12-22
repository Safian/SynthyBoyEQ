#pragma once
// Musical scales for the EQ graph (agent recommendation; interval tables are the standard 12-tone scale definitions):
// the notes of the chosen scale are highlighted on the frequency axis, and a band dragged with piano snap on lands on one of them.
// A scale is a 12-bit mask of pitch classes (bit 0 = C), already rotated to its root; 0 means no scale (every semitone).
#include <Interaction/Interaction.h>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>
namespace synthyboy::mpc {
inline constexpr int scaleCount=13;
inline constexpr const char* const scaleNames[scaleCount]={"Off","Major","Natural Minor","Harmonic Minor","Melodic Minor","Dorian","Phrygian","Lydian","Mixolydian","Locrian","Major Pentatonic","Minor Pentatonic","Blues"};
inline constexpr const char* const rootNames[12]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
// Pitch classes above the root, one bit per semitone (bit 0 = root).
inline constexpr std::uint16_t scaleIntervals(int scale) noexcept {
 constexpr auto m=[](std::initializer_list<int> steps){std::uint16_t v=0;for(int s:steps)v=std::uint16_t(v|(1u<<s));return v;};
 switch(scale){
  case 1:return m({0,2,4,5,7,9,11});
  case 2:return m({0,2,3,5,7,8,10});
  case 3:return m({0,2,3,5,7,8,11});
  case 4:return m({0,2,3,5,7,9,11});
  case 5:return m({0,2,3,5,7,9,10});
  case 6:return m({0,1,3,5,7,8,10});
  case 7:return m({0,2,4,6,7,9,11});
  case 8:return m({0,2,4,5,7,9,10});
  case 9:return m({0,1,3,5,6,8,10});
  case 10:return m({0,2,4,7,9});
  case 11:return m({0,3,5,7,10});
  case 12:return m({0,3,5,6,7,10});
  default:return 0;
 }
}
// The mask of `scale` (0 = Off) on `root` (0 = C .. 11 = B), pitch class 0 = C.
inline constexpr std::uint16_t scaleMask(int scale,int root) noexcept {
 const auto i=scaleIntervals(scale);if(!i)return 0;
 const int r=((root%12)+12)%12;
 return std::uint16_t(((i<<r)|(i>>(12-r)))&0xfffu);
}
inline constexpr bool inScale(std::uint16_t mask,int midi) noexcept {return !mask||((mask>>(((midi%12)+12)%12))&1u);}
// The frequency of the nearest note of the scale (every semitone when the mask is 0), A4 = 440 Hz.
inline std::optional<double> snapToScale(double hz,std::uint16_t mask) noexcept {
 if(!mask)return dsp::pianoSnap(hz);
 if(!std::isfinite(hz)||hz<=0)return {};
 const double exact=69+12*std::log2(hz/440);
 const int centre=int(std::lround(exact));
 int best=-1000;double bestDistance=1e9;
 for(int n=centre-6;n<=centre+6;++n)if(inScale(mask,n)&&std::abs(n-exact)<bestDistance){best=n;bestDistance=std::abs(n-exact);}
 if(best==-1000)return {};
 return 440*std::pow(2.,(best-69)/12.);
}
}

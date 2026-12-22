#pragma once
// Band colours of the overlay and of the native chip bars: one table, BandPalette.def.
#include <cstddef>
#include <cstdint>
#include <iterator>
namespace synthyboy::mpc {
struct BandColour {int firstSlot; std::uint32_t rgb; const char* name;};
inline constexpr BandColour bandColours[]={
#define BAND_COLOUR(first,rgb,name) {first,rgb,name},
#include "BandPalette.def"
#undef BAND_COLOUR
};
inline constexpr std::size_t bandColourCount=std::size(bandColours);
inline constexpr const BandColour& bandColour(std::size_t slot) noexcept {
 std::size_t at=0;
 for(std::size_t i=0;i<bandColourCount;++i)if(std::size_t(bandColours[i].firstSlot)<=slot)at=i;
 return bandColours[at];
}
// 0xRRGGBBAA as the overlay scenes take it.
inline constexpr std::uint32_t bandRgba(std::size_t slot,unsigned alpha=255) noexcept {return (bandColour(slot).rgb<<8)|alpha;}
}

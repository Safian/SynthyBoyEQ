#pragma once
// Graph-view and chip-row host parameters follow the advanced block. The overlay cannot read host
// parameters (it gets frames), so the control worker reads these, resamples the curves for the zoom window and publishes them in the frame
// (DisplayTelemetry::view). Toggles and the zoom / chip steps are bool flags; the momentary ones (act_*) are cleared by the plugin.
#include <SDKAdapter/HostAdvanced.h>
#include <SDKAdapter/NoteScale.h>
namespace synthyboy::mpc {
enum ViewParam:int {ViewRange,ViewZoom,ViewPan,ActZoomIn,ActZoomOut,ViewPiano,ViewSketch,ViewFullscreen,ViewMulti,ViewSpectrum,ViewKeys,ChipPage,ActChipPrev,ActChipNext,
 AnaRtaWeighting,AnaRtaAverage,AnaCompare,ViewScaleRoot,ViewScale,ViewList,ViewCount};
// ViewList: "Choice List Open", step k of choiceListSteps = the in-page list of id k is open (0 none). The skin writes it (dropdown opener, tap beside the drawer); the control worker writes it back to 0 when the list's
// parameter (ChoiceListTargets.h, generated with the skin) changed, the pattern of the Open MPC list panel. Continuous 0..1, no replacementStrings entry in the skin.
inline constexpr int choiceListSteps=25;
inline constexpr int viewHostBase=hostParamTotal;
inline constexpr int viewHostTotal=viewHostBase+ViewCount;
static_assert(viewHostTotal==appendedSlotBase,"Preserve the original view parameter indices");
inline constexpr int viewIndex(ViewParam p) noexcept {return viewHostBase+int(p);}
inline constexpr double viewRanges[]={6,12,18,30};
inline constexpr double viewZooms[]={1,1.5,2,3,4,6,8};
// Chip row: 18 numbered chips per page plus the "..." caption and one end chip. Page 0 shows bands 1 - 18 and 24, page 1 shows band 1 and 7 - 24 (chip_page keeps its 2 choices).
inline constexpr int chipsPerPage=18;
inline constexpr int chipBands=24;
inline constexpr bool chipShown(int page,int slot) noexcept {return page==0?(slot<chipsPerPage||slot==chipBands-1):(slot==0||slot>=chipBands-chipsPerPage);}
inline constexpr int chipPageFor(int slot,int current) noexcept {return chipShown(current,slot)?current:(slot<chipsPerPage?0:1);}
}

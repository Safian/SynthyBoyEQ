#pragma once
// Graph-view and chip-row host parameters follow the advanced block. The overlay cannot read host
// parameters (it gets frames), so the control worker reads these, resamples the curves for the zoom window and publishes them in the frame
// (DisplayTelemetry::view). Toggles and the zoom / chip steps are bool flags; the momentary ones (act_*) are cleared by the plugin.
#include <SDKAdapter/HostAdvanced.h>
#include <SDKAdapter/NoteScale.h>
namespace synthyboy::mpc {
enum ViewParam:int {ViewRange,ViewZoom,ViewPan,ActZoomIn,ActZoomOut,ViewPiano,ViewSketch,ViewFullscreen,ViewMulti,ViewSpectrum,ViewKeys,ChipPage,ActChipPrev,ActChipNext,
 AnaRtaWeighting,AnaRtaAverage,AnaCompare,ViewScaleRoot,ViewScale,ViewCount};
inline constexpr int viewHostBase=hostParamTotal;
inline constexpr int viewHostTotal=viewHostBase+ViewCount;
// The lists open in the host's own popup (ChoiceListSession.h). Gate k opens list k (ChoiceListTargets.h, generated with the skin): the popup is bound to it,
// so its name is the title and its three steps let a tap beside the drawer close it. The rows of the drawer and the two page buttons are shared by all lists.
// The skin writes 1 to a gate, a row or a page button and the plugin takes it back to 0 at once, so the next press is a change again.
inline constexpr int listSlots=24,listRows=10,listPages=4;
inline constexpr int listGateIndex(int k) noexcept {return viewHostTotal+k-1;}
inline constexpr int listRowBase=viewHostTotal+listSlots;
inline constexpr int listPrevIndex=listRowBase+listRows,listNextIndex=listPrevIndex+1,listPageIndex=listNextIndex+1;
// Behind the list keys: which half of a page is shown (the skin gates on them and the Q-Links follow them), then the knobs of the five tabs (QLinks.h).
enum PageView:int {ViewToolbar,ViewDynamic,ViewStereo,ViewOutput,PageViewCount};
inline constexpr int pageViewBase=listPageIndex+1;
inline constexpr const char* qLinkTabs[]={"eq","dynamic","analyzer","stereo","output"};
inline constexpr int qLinksPerTab=16,qLinkCount=5*qLinksPerTab;
inline constexpr int qLinkBase=pageViewBase+PageViewCount;
inline constexpr int completeHostParamTotal=qLinkBase+qLinkCount;
inline constexpr int viewIndex(ViewParam p) noexcept {return viewHostBase+int(p);}

inline constexpr double viewRanges[]={6,12,18,30};
inline constexpr double viewZooms[]={1,1.5,2,3,4,6,8};
// Chip row: 18 numbered chips per page plus the "..." caption and one end chip. Page 0 shows bands 1 - 18 and 24, page 1 shows band 1 and 7 - 24 (chip_page keeps its 2 choices).
inline constexpr int chipsPerPage=18;
inline constexpr int chipBands=24;
inline constexpr bool chipShown(int page,int slot) noexcept {return page==0?(slot<chipsPerPage||slot==chipBands-1):(slot==0||slot>=chipBands-chipsPerPage);}
inline constexpr int chipPageFor(int slot,int current) noexcept {return chipShown(current,slot)?current:(slot<chipsPerPage?0:1);}
}

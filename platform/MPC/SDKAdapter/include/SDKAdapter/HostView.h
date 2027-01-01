#pragma once
// Graph-view and chip-row host parameters follow the advanced block. The overlay cannot read host
// parameters (it gets frames), so the control worker reads these, resamples the curves for the zoom window and publishes them in the frame
// (DisplayTelemetry::view). Toggles and the zoom / chip steps are bool flags; the momentary ones (act_*) are cleared by the plugin.
#include <SDKAdapter/HostAdvanced.h>
#include <SDKAdapter/NoteScale.h>
#include <chrono>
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
inline constexpr int v1ExtBase=qLinkBase+qLinkCount;
inline constexpr int outDeltaIndex=v1ExtBase;
inline constexpr int dynamicStereoLinkProxyIndex=v1ExtBase+1;
inline constexpr int dynamicStereoLinkBase=v1ExtBase+2;
inline constexpr int dynamicStereoLinkIndex(std::size_t slot) noexcept {return dynamicStereoLinkBase+int(slot);}
inline constexpr int actViewFitIndex=dynamicStereoLinkBase+int(dsp::eq_parameters::capacity);   // Fit: Range +-12 dB, Zoom 100 %
inline constexpr int completeHostParamTotal=actViewFitIndex+1;
inline constexpr int viewIndex(ViewParam p) noexcept {return viewHostBase+int(p);}

inline constexpr double viewRanges[]={6,12,18,30};
// The shown display range. The chosen Range is the smallest view: the graph opens when a band, or the curve, leaves it, as in FabFilter Pro-Q
// (https://www.fabfilter.com/help/pro-q/using/eqdisplay). Pro-Q stays open; here the graph goes back once everything fits again, so a dial
// that went too far leaves nothing behind. Nothing moves under a finger on the graph, and it does not close while a finger is on a dial.
class GraphRange {
public:
 using Clock=std::chrono::steady_clock;
 struct Touch {bool graph=false,dial=false,playing=false;};
 static constexpr double widest=33,padding=1.05;   // room for the handle of a band at 30 dB
private:
 // Automation that comes and goes keeps the graph open.
 static constexpr std::chrono::milliseconds settle{700},settlePlaying{5000};
 double chosen_=0,target_=0,shown_=0;std::optional<Clock::time_point> fits_;
public:
 static double level(double chosen,double reach)noexcept{
  for(const double db:viewRanges)if(db>=chosen&&reach*padding<=db)return db;
  return widest;
 }
 // `reach`: the largest level that should be seen, in dB.
 void update(double chosen,double reach,Touch touch,Clock::time_point now)noexcept{
  const double wanted=level(chosen,reach);
  if(chosen!=chosen_){chosen_=chosen;fits_.reset();target_=wanted;}   // also a smaller range that was just chosen
  else if(touch.graph)fits_.reset();
  else if(wanted>=target_){target_=wanted;fits_.reset();}
  else if(touch.dial||!fits_)fits_=now;
  else if(now-*fits_>=(touch.playing?settlePlaying:settle)){target_=wanted;fits_.reset();}
  if(!shown_)shown_=target_;
 }
 // Fit: everything that fits goes now.
 void fit(double reach)noexcept{target_=level(chosen_,reach);fits_.reset();}
 double target()const noexcept{return target_;}
 // One picture on the way to the target, so that the eye can follow the scale.
 double step()noexcept{shown_+=(target_-shown_)*.35;if(std::abs(target_-shown_)<.1)shown_=target_;return shown_;}
};
inline constexpr double viewZooms[]={1,1.5,2,3,4,6,8};
// Chip row: 18 numbered chips per page plus the "..." caption and one end chip. Page 0 shows bands 1 - 18 and 24, page 1 shows band 1 and 7 - 24 (chip_page keeps its 2 choices).
inline constexpr int chipsPerPage=18;
inline constexpr int chipBands=24;
inline constexpr bool chipShown(int page,int slot) noexcept {return page==0?(slot<chipsPerPage||slot==chipBands-1):(slot==0||slot>=chipBands-chipsPerPage);}
inline constexpr int chipPageFor(int slot,int current) noexcept {return chipShown(current,slot)?current:(slot<chipsPerPage?0:1);}
}

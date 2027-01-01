#pragma once
// The hardware knobs (Q-Links). A tab maps its sixteen knobs to sixteen parameters for good (Q-Links.json), while the controls that stand in a bank
// change with the view, the analyzer mode and the filter type. So every knob has a parameter of its own that stands for the control shown at its place:
// QLinkTargets.h (generated with the skin) lists the targets, the gates decide which one is meant now. The pattern of the Q router of SynthyBoy
// (shell-mpc/q_router.h), with one set of knobs per tab: the plugin does not have to know which tab is open.
#include <SDKAdapter/HostView.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iterator>
#include <optional>
#include <string_view>
namespace synthyboy::mpc {
// One possible target of a knob. The first row of a knob whose gate stands within first..last (of `count` steps) counts; gate -1 = always.
// target -1 = nothing to turn. steps = values of a stepped target, 0 = continuous.
struct QLinkRow {int knob,target,gate,first,last,count,steps;};
}
#include <SDKAdapter/QLinkTargets.h>
namespace synthyboy::mpc {
// The title of a knob: the name of its parameter without the section that the page shows anyway ("Dynamic Threshold" -> "Threshold"), as on the
// Q-Links of SynthyBoy. "Match" stays, its Smoothing stands beside that of the analyzer, and so does the section of a switch: "On" alone says nothing.
// The result is the end of `name`, so it is terminated too.
inline constexpr std::string_view qLinkTitle(std::string_view name)noexcept{
 for(const std::string_view section:{"Selected ","Band ","Dynamic ","Spectral ","Analyzer ","Spectrogram ","Waterfall ","RTA ","Graph ","Note ","Limiter ","Stereo "})
  if(name.size()>section.size()+2&&name.substr(0,section.size())==section)return name.substr(section.size());
 return name;
}
class QLinks {
 // A stepped target takes one step per this much travel: the knob writes an absolute 0..1 in increments of 1/128, which is far too slow for a switch
 // and too fast for 24 bands. Both numbers are measured (SynthyBoy, Key 61 and XL).
 static constexpr float increment=1.f/128.f,stepTravel=6.f/128.f,tolerance=1e-6f;
 static constexpr int maxSteps=4;   // a longer jump in one write is the host taking over a value, no turn
 static constexpr int none=-2;      // the host has not been told a target yet
 struct Knob {
  std::atomic<int> told{none};      // the target the host was told
  std::atomic<float> last{0};       // the value the host holds
  std::atomic<float> base{0},reported{0},travel{0};
 };
 std::array<Knob,qLinkCount> knobs_{};
 // The rows stand in the order of the knobs: where those of each knob start. The control thread asks for all 80 in every cycle.
 static constexpr auto first=[]{
  std::array<int,qLinkCount+1> at{};int row=0;
  for(int knob=0;knob<=qLinkCount;++knob){
   while(row<int(std::size(qLinkRows))&&qLinkRows[row].knob<knob)++row;
   at[std::size_t(knob)]=row;
  }
  return at;
 }();
 static_assert([]{for(std::size_t i=1;i<std::size(qLinkRows);++i)if(qLinkRows[i].knob<qLinkRows[i-1].knob)return false;return qLinkRows[0].knob>=0&&first[qLinkCount]==int(std::size(qLinkRows));}());
 template<class Read> static const QLinkRow* find(int knob,Read&& read) noexcept {
  for(int i=first[std::size_t(knob)];i<first[std::size_t(knob)+1];++i){
   const auto& row=qLinkRows[i];
   const int step=row.gate<0?row.first:int(std::lround(read(row.gate)*float(row.count-1)));
   if(step>=row.first&&step<=row.last)return row.target<0?nullptr:&row;
  }
  return nullptr;
 }
public:
 template<class Read> static int target(int knob,Read&& read) noexcept {const auto* row=find(knob,read);return row?row->target:-1;}
 struct Edit {int target;float value;};
 // Host thread: the knob was turned to `value`. The edit of its target, or nothing.
 template<class Read> std::optional<Edit> write(int knob,float value,Read&& read) noexcept {
  if(!std::isfinite(value))return {};
  auto& k=knobs_[std::size_t(knob)];
  const auto* row=find(knob,read);
  if(!row||k.told.load(std::memory_order_acquire)!=row->target){k.base=value;k.last=value;return {};}   // still the value of the control that stood here before
  const float now=read(row->target);
  if(row->steps<2){
   k.last=value;
   if(std::abs(value-now)<=tolerance)return {};
   return Edit{row->target,value};
  }
  // The host goes on from its own last write while the knob turns, and from the reported value when it is touched again: the distance that looks
  // like one increment is the turn.
  const float fromBase=value-k.base,fromReport=value-k.reported;
  const float turn=std::abs(fromBase)<=tolerance?fromReport:std::abs(fromReport)<=tolerance?fromBase
   :std::abs(std::abs(fromReport)-increment)<std::abs(std::abs(fromBase)-increment)?fromReport:fromBase;
  k.base=value;
  if(std::abs(value-now)<=tolerance){k.travel=0;return {};}   // the echo of a report
  k.last=value;
  if(std::abs(turn)>float(maxSteps)*stepTravel){k.travel=0;return {};}
  float travel=k.travel;
  if((turn>0)!=(travel>0))travel=0;   // a new direction starts again
  travel+=turn;
  const int steps=std::min(maxSteps,int(std::abs(travel)/stepTravel+1e-3f));
  const int at=int(std::lround(now*float(row->steps-1))),next=std::clamp(at+(travel>0?steps:-steps),0,row->steps-1);
  travel-=std::copysign(float(steps)*stepTravel,travel);
  k.travel=steps&&next==at?0.f:travel;   // the end of the list
  if(next==at)return {};
  return Edit{row->target,float(next)/float(row->steps-1)};
 }
 // Any thread: the parameter of a knob was overwritten (a state load), the host has to be told again.
 void forget(int knob) noexcept {knobs_[std::size_t(knob)].told.store(none,std::memory_order_release);}
 // Control thread: tells the host every knob whose target or value is another one now. True when a target changed, so its name has to be read again.
 template<class Read,class Report> bool sync(Read&& read,Report&& report) {
  bool renamed=false;
  for(int i=0;i<qLinkCount;++i){
   auto& k=knobs_[std::size_t(i)];
   const int now=target(i,read);
   const float value=now<0?0.f:read(now);
   const bool other=k.told.load(std::memory_order_relaxed)!=now;
   if(!other&&std::abs(value-k.last)<=tolerance)continue;
   if(other)k.travel=0;   // base stays: a knob that is being turned goes on from its own last write
   k.last=value;k.reported=value;
   report(i,value);
   if(other){k.told.store(now,std::memory_order_release);renamed=true;}
  }
  return renamed;
 }
};
}

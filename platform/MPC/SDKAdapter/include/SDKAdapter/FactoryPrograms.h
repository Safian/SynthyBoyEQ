#pragma once
// The factory programs of the MPC's preset selector: starting points for common tracks, written as bands so that they
// do not depend on the order of the host parameters. The second group follows a frequency map of a mix: its cuts, ranges,
// boosts and the Q of the dynamic bands; thresholds and times are choices of this project. None of them adds delay, so each one also takes effect during playback.
#include <SDKAdapter/HostBank.h>
#include <array>
#include <cstring>
#include <string_view>
namespace synthyboy::mpc {
struct ProgramBand {
 dsp::FilterType type;double frequency,gain,q=1,slope=0;dsp::Placement placement=dsp::Placement::Stereo;
 double rangeDb=0,thresholdDb=0,attackMs=0,releaseMs=0;   // a Range other than 0 makes the band dynamic
};
struct FactoryProgram {const char* name;std::array<ProgramBand,6> bands;std::size_t count;};
inline const auto& factoryPrograms(){
 using T=dsp::FilterType;using P=dsp::Placement;
 static constexpr double flat=.71;
 // Names have at most 23 characters (the program name buffer of the SDK).
 static constexpr FactoryProgram programs[]={
  {"Init",{},0},
  {"Vocal Clarity",{{{T::LowCut,90,0,flat,18},{T::Bell,280,-2.5,1.2},{T::Bell,3500,2,.9},{T::HighShelf,10000,3,flat}}},4},
  {"Vocal De-Ess",{{{T::LowCut,90,0,flat,18},{T::Bell,7000,0,1.6,0,P::Stereo,-8,-32,1,60}}},2},
  {"Kick Punch",{{{T::LowCut,25,0,flat,12},{T::Bell,62,3.5,1.2},{T::Bell,350,-4.5,1.2},{T::Bell,3800,3.5,1}}},4},
  {"Snare Snap",{{{T::LowCut,85,0,flat,18},{T::Bell,200,2.5,1.2},{T::Bell,550,-3,1.4},{T::Bell,5000,3,.9}}},4},
  {"Hats Clean",{{{T::LowCut,350,0,flat,24},{T::Bell,3200,-2,1.2},{T::HighShelf,10000,2,flat}}},3},
  {"Bass Focus",{{{T::LowCut,30,0,flat,18},{T::Bell,85,2,1},{T::Bell,260,-3,1.1},{T::Bell,900,2,1}}},4},
  {"Bass Tamer",{{{T::LowCut,30,0,flat,18},{T::Bell,110,0,.8,0,P::Stereo,-6,-24,15,160}}},2},
  {"Guitar and Keys",{{{T::LowCut,100,0,flat,12},{T::Bell,300,-2,1},{T::Bell,2500,1.5,.8},{T::HighShelf,9000,1.5,flat}}},4},
  {"Bus Polish",{{{T::LowShelf,90,1.5,flat},{T::Bell,320,-1.5,.7},{T::HighShelf,11000,2,flat}}},3},
  {"Harshness Control",{{{T::Bell,3200,0,1,0,P::Stereo,-5,-30,5,120}}},1},
  {"Mono Low End",{{{T::LowCut,120,0,flat,24,P::Side}}},1},
  {"Wide Air",{{{T::Bell,300,-1,.8,0,P::Side},{T::HighShelf,9000,2.5,flat,0,P::Side}}},2},
  {"Telephone",{{{T::LowCut,400,0,flat,24},{T::HighCut,3400,0,flat,24},{T::Bell,1600,5,1.2}}},3},
  // Sub and mid bass meet at 100 Hz with 48 dB/oct, the only place for slopes that steep.
  {"Sub Bass",{{{T::LowCut,28,0,flat,24},{T::HighCut,100,0,flat,48},{T::LowCut,120,0,flat,24,P::Side}}},3},
  {"Mid Bass",{{{T::LowCut,100,0,flat,48},{T::Bell,250,2,1},{T::Bell,1500,2,.9},{T::Bell,3000,0,2,0,P::Stereo,-4,-28,5,90}}},4},
  {"Reese Bass",{{{T::LowCut,100,0,flat,48},{T::Bell,250,0,1.5,0,P::Stereo,-4,-24,10,90},{T::Bell,1800,2.5,1},{T::LowCut,120,0,flat,24,P::Side},{T::HighCut,18000,0,flat,12}}},5},
  {"Kick Tight",{{{T::LowCut,35,0,flat,24},{T::Bell,95,2.5,1.2},{T::Bell,300,-3.5,1.1},{T::Bell,3500,2,1}}},4},
  {"Ghost Kick",{{{T::LowCut,85,0,flat,18},{T::HighCut,8000,0,flat,12}}},2},
  {"Snare Crack",{{{T::LowCut,120,0,flat,18},{T::Bell,210,2,1.3},{T::Bell,4500,2.5,.8}}},3},
  {"Hats Smooth",{{{T::LowCut,500,0,flat,24},{T::Bell,6500,0,3,0,P::Stereo,-5,-32,1,45},{T::HighShelf,11000,1.5,flat}}},3},
  {"Vocal Upfront",{{{T::LowCut,100,0,flat,18},{T::Bell,250,0,1.2,0,P::Stereo,-3,-26,10,100},{T::Bell,3200,2,.9},{T::Bell,6500,0,2.5,0,P::Stereo,-8,-32,1,60},{T::HighShelf,11000,2,flat}}},5},
  {"Pad and Lead",{{{T::LowCut,200,0,flat,18},{T::Bell,2200,-2.5,.7}}},2},
  {"Reverb Return",{{{T::LowCut,300,0,flat,12},{T::HighCut,8000,0,flat,12}}},2},
  {"Master Finish",{{{T::LowCut,27,0,flat,12},{T::LowCut,110,0,flat,24,P::Side},{T::Bell,3000,0,2,0,P::Stereo,-3,-26,5,120},{T::HighShelf,11000,1.5,flat},{T::HighShelf,11000,1,flat,0,P::Side},{T::HighCut,19000,0,flat,12}}},6},
 };
 return programs;
}
inline std::size_t programCount(){return std::size(factoryPrograms());}
inline int programByName(std::string_view name){for(std::size_t i=0;i<programCount();++i)if(name==factoryPrograms()[i].name)return int(i);return -1;}
// `defaults`: the factory value of every host parameter. The bands take the first slots in the order of the table.
inline HostSnapshot programSnapshot(const FactoryProgram& program,HostSnapshot snap){
 plugin::PluginConfig c;
 for(std::size_t s=0;s<program.count;++s){
  const auto& p=program.bands[s];
  auto& b=c.bands[s].emplace();
  b.type=p.type;b.frequency=p.frequency;b.gain=p.gain;b.q=p.q;b.cutSlope=p.slope;b.placement=p.placement;b.enabled=true;
  if(p.rangeDb!=0){
   auto& d=c.dynamics[s].emplace();
   d.type=p.type;d.frequency=p.frequency;d.q=p.q;d.placement=p.placement;d.enabled=true;
   d.rangeDb=p.rangeDb;d.thresholdDb=p.thresholdDb;d.attackMs=p.attackMs;d.releaseMs=p.releaseMs;
  }
 }
 encodeBands(c,snap);
 std::copy(snap.dynamics[0].begin(),snap.dynamics[0].end(),snap.pages.begin());   // the first band's dynamic fields are the first page fields
 return snap;
}
}

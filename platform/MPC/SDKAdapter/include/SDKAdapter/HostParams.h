#pragma once
// Single ordered table of every host parameter. Host index = position in this table.
// The plugin constructor registers exactly this list (Plugin::addParam order); the host-side test
// compares the ids with params.lock so an index never moves silently (automation,
// Q-Link maps and skins bind by index); index 0 is reserved and harmless.
#include <SDKAdapter/BandBinding.h>
#include <SDKAdapter/ChoiceListTargets.h>
#include <SDKAdapter/PageHostFields.h>
#include <SDKAdapter/HostActions.h>
#include <SDKAdapter/HostBank.h>
#include <SDKAdapter/HostView.h>
#include <string>
#include <utility>
#include <vector>
namespace synthyboy::mpc {
struct HostParam {
 enum class Kind {Float,Int,Choice,Bool};
 Kind kind=Kind::Float;
 std::string id,label,unit;
 float min=0,max=1,def=0;
 int decimals=3;
 std::vector<std::string> choices;
 char curve='l';   // 'l' linear, 'g' logarithmic (Float only; same mapping as mpc::Param)
};
inline std::vector<std::string> splitChoices(std::string_view s){
 std::vector<std::string> out;if(s.empty())return out;
 for(std::size_t at=0;;){const auto bar=s.find('|',at);out.emplace_back(s.substr(at,bar==std::string_view::npos?bar:bar-at));if(bar==std::string_view::npos)break;at=bar+1;}
 return out;
}
inline HostParam::Kind hostKind(AdvKind k){
 using K=HostParam::Kind;
 switch(k){case AdvKind::Int:return K::Int;case AdvKind::Choice:return K::Choice;case AdvKind::Bool:return K::Bool;case AdvKind::Float:break;}
 return K::Float;
}
// A setting that waits for STOP (it changes the delay) would make a lane that does nothing while the song plays.
inline bool hostParamAutomatable(std::string_view id) noexcept {
 if(id=="reserved"||id=="overlay_instance"||id=="chip_page"||
    id=="limiter_enabled"||id=="limiter_lookaheadMs"||id=="limiter_mode")return false;
 for(const auto& f:advFields)if(f.id==id)return f.role=='L'&&id!="spectral_delta";   // a way to listen
 if(id.rfind("adv_latency",0)==0||id.rfind("view_",0)==0||id.rfind("q_",0)==0||id.rfind("act_",0)==0||id.rfind("selected_",0)==0)return false;
 if(id=="match_capture_source"||id=="match_capture_reference"||id=="match_generate"||id=="match_apply"||id=="match_clear"||id=="out_delta")return false;
 return true;
}
// Names the MPC shows in the value editor, the Q-Link overlay and the automation list: full words, one name per parameter, at most 31 characters (the SDK's
// name buffer). A project stores the index, so a name may change and the order may not.
inline std::string bandName(const std::string& n){return "Band "+n+" ";}
inline std::string bandName(std::size_t n){return bandName(std::to_string(n));}
inline std::vector<HostParam> hostParams(){
 using K=HostParam::Kind;
 std::vector<HostParam> p;
 const auto flt=[&](std::string id,std::string label,float lo,float hi,float def,const char* unit="",int decimals=2){
  p.push_back({K::Float,std::move(id),std::move(label),unit,lo,hi,def,decimals,{}});
 };
 const auto logarithmic=[&](std::string id,std::string label,float lo,float hi,float def,const char* unit,int decimals){
  flt(std::move(id),std::move(label),lo,hi,def,unit,decimals);p.back().curve='g';
 };
 const auto norm=[&](std::string id,std::string label,float def){flt(std::move(id),std::move(label),0.f,1.f,def,"",3);};
 const auto integer=[&](std::string id,std::string label,int lo,int hi,int def){
  p.push_back({K::Int,std::move(id),std::move(label),"",float(lo),float(hi),float(def),0,{}});
 };
 const auto flag=[&](std::string id,std::string label,bool def){
  p.push_back({K::Bool,std::move(id),std::move(label),"",0.f,1.f,def?1.f:0.f,0,{}});
 };
 const auto choice=[&](std::string id,std::string label,std::vector<std::string> choices,int def=0){
  const float hi=choices.empty()?0.f:float(choices.size()-1);
  p.push_back({K::Choice,std::move(id),std::move(label),"",0.f,hi,float(def),0,std::move(choices)});
 };
 constexpr std::size_t slots=dsp::eq_parameters::capacity;
 constexpr int fields=int(plugin::bandFieldCount);
 // Index 0: the host writes it on every prepare and STOP, so it must change nothing.
 flag("reserved","Reserved",false);
 for(std::size_t s=0;s<slots;++s)for(int f=0;f<fields;++f){
  const auto& descriptor=plugin::bandFields[f];
  const auto defaults=slotDefaultBand(s);
  auto value=BandBinding::read(defaults,descriptor.field).value_or(0.);
  if(descriptor.field==plugin::BandParameter::Enabled)value=0;
  norm("b"+std::to_string(s+1)+"_"+std::string(descriptor.key),bandName(s+1)+std::string(descriptor.label),float(value));
 }
 const auto defaultsConfig=pageHostDefaults();
 for(const auto& f:pageHostFields){
  const auto value=PageBinding::readConfig(defaultsConfig,f.owner,f.key,pageSlot(f)).value_or(0.);
  const std::string owner=pageSlot(f)?bandName(1)+"Dynamic ":"";   // DYNAMIC_* are the values of the first band
  norm(std::string(f.tab)+"_"+std::string(f.key),owner+std::string(f.label),float(value));
 }
 integer("selected_band","Selected Band",1,int(slots),1);
 for(int f=0;f<fields;++f){
  const auto& d=plugin::bandFields[f];
  norm("selected_"+std::string(d.key),"Band "+std::string(d.label),p[bandHostIndex(0,f)].def);
 }
 norm("overlay_instance","Overlay Instance",0.f);
 choice("analyzer_mode","Analyzer Mode",{"Spectrum","RTA","Spectrogram","Waterfall","Goniometer","Stereo Frequency","Waveform"});
 choice("analyzer_source","Analyzer Source",{"Pre + Post","Pre","Post"});
 flt("analyzer_smoothing","Analyzer Smoothing",0,500,80,"ms",0);
 flt("analyzer_tilt","Analyzer Tilt",-6,6,4.5f,"dB/oct",1);   // a balanced mix reads about level, as in Pro-Q
 flt("analyzer_range","Analyzer Range",36,120,96,"dB",0);
 flag("analyzer_freeze","Analyzer Freeze",false);
 flag("analyzer_hold","Analyzer Peak Hold",false);
 integer("analyzer_rta_resolution","RTA Bands per Octave",1,6,3);
 flt("analyzer_speed","Analyzer History Speed",.125f,1,1,"",2);
 choice("analyzer_palette","Spectrogram Palette",{"Heat","Ice","Mono"});
 flt("analyzer_decay","Waterfall Decay",0,60,12,"dB/s",0);
 flt("analyzer_angle","Waterfall Depth",.1f,.5f,.4f,"",2);
 choice("analyzer_fft_size","Analyzer FFT Size",{"1024","2048","4096","8192"},1);
 choice("analyzer_window","Analyzer FFT Window",{"Rectangular","Hann","Hamming","Blackman"},1);
 flag("match_capture_source","Match Capture Source",false);
 flag("match_capture_reference","Match Capture Reference",false);
 flag("match_generate","Generate Match",false);
 integer("match_bands","Match Bands",1,24,8);
 flt("match_smoothing","Match Smoothing",0,1,.25f,"oct",2);
 choice("match_reference_input","Match Reference Input",{"Pre EQ","Post EQ","Pre Right"});
 flag("match_apply","Apply Match",false);
 flag("match_clear","Clear Match",false);
 flt("match_amount","Match Amount",0,1,1,"",2);
 for(std::size_t slot=1;slot<slots;++slot)for(std::size_t f=0;f<dynamicFieldCount;++f){
  const auto& field=pageHostFields[f];
  norm("d"+std::to_string(slot+1)+"_"+std::string(field.key),bandName(slot+1)+"Dynamic "+std::string(field.label),p[dynamicHostIndex(0,f)].def);
 }
 {
  // The aliases use the physical units; the stable backing values stay normalized.
  using namespace dsp;
  flt("selected_dynamic_thresholdDb","Dynamic Threshold",dynamics_parameters::thresholdMin,dynamics_parameters::thresholdMax,dynamics_parameters::thresholdDefault,"dB",1);
  flt("selected_dynamic_rangeDb","Dynamic Range",dynamic_parameters::rangeMin,dynamic_parameters::rangeMax,dynamic_parameters::rangeDefault,"dB",1);
  logarithmic("selected_dynamic_attackMs","Dynamic Attack",attackDialMin,envelope_parameters::attackMax,envelope_parameters::attackDefault,"ms",1);
  logarithmic("selected_dynamic_releaseMs","Dynamic Release",releaseDialMin,envelope_parameters::releaseMax,envelope_parameters::releaseDefault,"ms",1);
  logarithmic("selected_dynamic_ratio","Dynamic Ratio",dynamics_parameters::ratioMin,dynamics_parameters::ratioMax,dynamics_parameters::ratioDefault,"",2);
  flt("selected_dynamic_kneeDb","Dynamic Knee",dynamics_parameters::kneeMin,dynamics_parameters::kneeMax,dynamics_parameters::kneeDefault,"dB",1);
  flag("selected_dynamic_enabled","Dynamic On",false);
 }
 {
  using namespace dsp::limiter_parameters;
  flag("limiter_enabled","Limiter On",false);
  flt("limiter_thresholdDb","Limiter Threshold",thresholdMin,thresholdMax,thresholdDefault,"dB",1);
  flt("limiter_ceilingDb","Limiter Ceiling",ceilingMin,ceilingMax,ceilingDefault,"dB",1);
  logarithmic("limiter_releaseMs","Limiter Release",releaseDialMin,releaseMax,releaseDefault,"ms",0);
  flt("limiter_lookaheadMs","Limiter Lookahead",lookaheadMin,lookaheadMax,lookaheadDefault,"ms",1);
  choice("limiter_mode","Limiter Peak Mode",{"Sample Peak","True Peak"});
  flt("limiter_channelLink","Limiter Channel Link",linkMin,linkMax,linkDefault,"",2);
 }
 // Toolbar actions (momentary: the plugin acts on a rising edge while running and clears the flag), then the
 // selected-band aliases of the per-slot extras, then the per-slot extras (HostActions.h).
 flag("act_undo","Undo",false);
 flag("act_redo","Redo",false);
 choice("ab_slot","A/B Setting",{"A","B"});
 flag("act_ab_copy","Copy A/B",false);
 flag("act_band_add","Add Band",false);
 flag("act_band_delete","Delete Band",false);
 flag("act_band_duplicate","Duplicate Band",false);
 flag("act_band_split","Split Band",false);
 choice("split_mode","Split Into",{"L / R","M / S"});
 flag("selected_solo","Band Solo",false);
 flag("stereo_mono","Mono Output",false);
 choice("selected_dynamic_mode","Dynamic Mode",{"Above","Below"},int(extraDefault(0)));
 choice("selected_dynamic_detector","Dynamic Detector",{"Peak","RMS"},int(extraDefault(1)));
 flag("selected_dynamic_autoTiming","Dynamic Auto Timing",extraDefault(2)>=.5f);
 flag("selected_dynamic_autoThreshold","Dynamic Auto Threshold",extraDefault(3)>=.5f);
 choice("selected_dynamic_trigger","Dynamic Trigger",{"Linked","Free"},int(extraDefault(4)));
 for(std::size_t slot=0;slot<slots;++slot)for(std::size_t f=0;f<extraFieldCount;++f){
  const auto& e=extraFields[f];
  const auto proxy=p[std::size_t(extraProxyBase)+f];
  const auto n=std::to_string(slot+1);
  p.push_back({proxy.kind,"d"+n+"_"+std::string(e.id),bandName(n)+"Dynamic "+std::string(e.label),"",proxy.min,proxy.max,proxy.def,proxy.decimals,proxy.choices});
 }
 // Advanced settings (HostAdvanced.h, AdvancedHostFields.def): global parameters, then the selected-slot aliases of the new per-slot values, then the per-slot values.
 for(const auto& f:advFields){
  auto choices=splitChoices(f.choices);
  const float hi=f.kind==AdvKind::Choice?float(choices.size()-1):f.hi,lo=f.kind==AdvKind::Choice?0.f:f.lo;
  p.push_back({hostKind(f.kind),std::string(f.id),std::string(f.label),std::string(f.unit),lo,hi,f.def,f.decimals,std::move(choices),f.curve});
 }
 const auto appendSlotProxy=[&](const SlotField& f){
  auto choices=splitChoices(f.choices);
  const float hi=f.kind==AdvKind::Choice?float(choices.size()-1):f.hi,lo=f.kind==AdvKind::Choice?0.f:f.lo;
  p.push_back({hostKind(f.kind),std::string(f.proxy),(f.prefix=="b"?"Band ":"Dynamic ")+std::string(f.label),std::string(f.unit),lo,hi,f.def,f.decimals,std::move(choices),f.curve});
 };
 const auto appendSlotParameter=[&](std::size_t slot,SlotIndex field){
  const auto& f=slotFields[field];
  const auto proxy=p[std::size_t(slotProxyIndex(field))];
  const auto n=std::to_string(slot+1);
  const std::string prefix(f.prefix);
  p.push_back({proxy.kind,prefix+n+"_"+std::string(f.key),bandName(n)+(prefix=="b"?"":"Dynamic ")+std::string(f.label),proxy.unit,proxy.min,proxy.max,proxy.def,proxy.decimals,proxy.choices,proxy.curve});
 };
 for(int f=0;f<SlotCount;++f)appendSlotProxy(slotFields[f]);
 for(std::size_t slot=0;slot<slots;++slot)for(int f=0;f<SlotCount;++f)appendSlotParameter(slot,SlotIndex(f));
 // Graph view and chip row (HostView.h): display range, zoom window, piano snap, sketch, fullscreen, multi-select, spectrum and key guides, chip page, analyzer extras.
 choice("view_range","Graph Range",{"±6 dB","±12 dB","±18 dB","±30 dB"},1);
 choice("view_zoom","Graph Zoom",{"100 %","150 %","200 %","300 %","400 %","600 %","800 %"});
 flt("view_pan","Graph Pan",0.f,1.f,.5f,"",3);
 flag("act_zoom_in","Zoom In",false);
 flag("act_zoom_out","Zoom Out",false);
 flag("view_piano","Piano Snap",false);
 flag("view_sketch","EQ Sketch",false);
 flag("view_fullscreen","Graph Fullscreen",false);
 flag("view_multi","Multi Select",false);
 flag("view_spectrum","Graph Spectrum",true);
 flag("view_keys","Graph Keyboard",true);
 choice("chip_page","Band Page",{"1 - 18","7 - 24"});
 flag("act_chip_prev","Previous Bands",false);
 flag("act_chip_next","Next Bands",false);
 choice("analyzer_rta_weighting","RTA Weighting",{"Flat","A","C"});
 flt("analyzer_rta_average","RTA Average",0.f,2000.f,80.f,"ms",0);
 choice("analyzer_compare","Analyzer Compare",{"Off","Reference","Difference"});
 // Scale of the note guides and the piano snap (NoteScale.h): root note and scale, Off = every semitone.
 choice("view_scale_root","Note Scale Root",{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"});
 choice("view_scale","Note Scale",{"Off","Major","Natural Minor","Harmonic Minor","Melodic Minor","Dorian","Phrygian","Lydian","Mixolydian","Locrian","Major Pentatonic","Minor Pentatonic","Blues"});
 // The keys of the lists (HostView.h listGateIndex). The host's popup shows the name of the gate as its title.
 for(int k=1;k<=listSlots;++k){
  const auto number=std::to_string(k);
  choice("view_list_"+number,"Select "+(k<=choiceListCount?p[std::size_t(choiceListTargets[k-1])].label:"List "+number),{"-","List","-"});
 }
 for(int r=1;r<=listRows;++r)flag("view_list_row_"+std::to_string(r),"List Row "+std::to_string(r),false);
 flag("view_list_prev","List Previous",false);
 flag("view_list_next","List Next",false);
 choice("view_list_page","List Page",{"1","2","3","4"});
 // The shown half of a page (HostView.h PageView).
 flag("view_toolbar","Toolbar Notes",false);
 choice("view_dynamic","Dynamic View",{"Dynamic EQ","Spectral Dynamics"});
 choice("view_stereo","Stereo View",{"Global","Per-Band"});
 choice("view_output","Output View",{"Main","Advanced"});
 // The hardware knobs of each tab (QLinks.h). The host shows the name and the value of the control a knob turns now.
 for(const std::string tab:qLinkTabs)for(int k=1;k<=qLinksPerTab;++k)flt("q_"+tab+"_"+std::to_string(k),"Q-Link "+tab+" "+std::to_string(k),0.f,1.f,0.f,"",3);
 // 1.0 scope extensions appended after Q-Links (indices 803..829), preserving all existing indices 0..802.
 flag("out_delta","EQ Delta Listen",false);
 flt("selected_dynamic_stereoLink","Dynamic Stereo Link",0.f,100.f,100.f,"%",0);
 for(std::size_t slot=0;slot<slots;++slot){
  const auto n=std::to_string(slot+1);
  flt("d"+n+"_stereoLink",bandName(n)+"Dynamic Stereo Link",0.f,100.f,100.f,"%",0);
 }
 flag("act_view_fit","Fit Graph",false);
 return p;
}
}

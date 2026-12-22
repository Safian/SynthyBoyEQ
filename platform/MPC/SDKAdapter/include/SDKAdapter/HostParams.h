#pragma once
// Single ordered table of every host parameter. Host index = position in this table.
// The plugin constructor registers exactly this list (Plugin::addParam order); the host-side test
// compares the ids with params.lock so an index never moves silently (saved projects, automation,
// Q-Link maps and skins bind by index). Append only; index 0 is reserved and harmless.
#include <SDKAdapter/BandBinding.h>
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
 char curve='l';   // 'l' linear, 'g' logarithmic, 's' skew 0.4 (Float only; same mapping as mpc::Param)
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
inline bool hostParamAutomatable(std::string_view id) noexcept {
 if(id=="reserved"||id=="overlay_instance"||id=="chip_page"||
    id=="adv_state"||id=="out_autoGainDb"||id=="out_autoGainCapture"||id=="sidechain_listen")return false;
 if(id.rfind("adv_latency",0)==0||id.rfind("view_",0)==0||id.rfind("act_",0)==0||id.rfind("selected_",0)==0)return false;
 if(id=="match_capture_source"||id=="match_capture_reference"||id=="match_generate"||id=="match_apply"||id=="match_clear")return false;
 return true;
}
inline std::vector<HostParam> hostParams(){
 using K=HostParam::Kind;
 std::vector<HostParam> p;
 const auto flt=[&](std::string id,std::string label,float lo,float hi,float def,const char* unit="",int decimals=2){
  p.push_back({K::Float,std::move(id),std::move(label),unit,lo,hi,def,decimals,{}});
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
  auto value=BandBinding::read(defaults,descriptor.field,48000).value_or(0.);
  if(descriptor.field==plugin::BandParameter::Enabled)value=0;
  norm("b"+std::to_string(s+1)+"_"+std::string(descriptor.key),"B"+std::to_string(s+1)+" "+std::string(descriptor.label),float(value));
 }
 const auto defaultsConfig=pageHostDefaults();
 for(const auto& f:pageHostFields){
  const auto value=PageBinding::readConfig(defaultsConfig,f.owner,f.key,pageSlot(f)).value_or(0.);
  norm(std::string(f.tab)+"_"+std::string(f.key),std::string(f.label),float(value));
 }
 integer("selected_band","Selected band",1,int(slots),1);
 for(int f=0;f<fields;++f){
  const auto& d=plugin::bandFields[f];
  norm("selected_"+std::string(d.key),"Selected "+std::string(d.label),p[bandHostIndex(0,f)].def);
 }
 norm("overlay_instance","Overlay Instance",0.f);
 choice("analyzer_mode","Analyzer Mode",{"Spectrum","RTA","Spectrogram","Waterfall","Goniometer","Stereo Frequency","Waveform"});
 choice("analyzer_source","Spectrum Source",{"Pre + Post","Pre","Post"});
 flt("analyzer_smoothing","Smoothing",0,500,80,"ms",0);
 flt("analyzer_tilt","Tilt",-6,6,0,"dB/oct",1);
 flt("analyzer_range","Range",36,120,96,"dB",0);
 flag("analyzer_freeze","Freeze",false);
 flag("analyzer_hold","Peak Hold",false);
 integer("analyzer_rta_resolution","Bands per Octave",1,6,3);
 flt("analyzer_speed","History Speed",.125f,1,1,"",2);
 choice("analyzer_palette","Palette",{"Heat","Ice","Mono"});
 flt("analyzer_decay","Waterfall Decay",0,60,12,"dB/s",0);
 flt("analyzer_angle","Waterfall Depth",.1f,.5f,.4f,"",2);
 choice("analyzer_fft_size","FFT Size",{"1024","2048","4096","8192"},1);
 choice("analyzer_window","FFT Window",{"Rectangular","Hann","Hamming","Blackman"},1);
 flag("match_capture_source","Capture Source",false);
 flag("match_capture_reference","Capture Reference",false);
 flag("match_generate","Generate Match",false);
 integer("match_bands","Match Bands",1,24,8);
 flt("match_smoothing","Match Smoothing",0,1,.25f,"oct",2);
 choice("match_reference_input","Reference Input",{"Pre Left","Post Left","Pre Right"});
 flag("match_apply","Apply Match",false);
 flag("match_clear","Clear Match",false);
 flt("match_amount","Match Amount",0,1,1,"",2);
 for(std::size_t slot=1;slot<slots;++slot)for(std::size_t f=0;f<dynamicFieldCount;++f){
  const auto& field=pageHostFields[f];
  norm("d"+std::to_string(slot+1)+"_"+std::string(field.key),"D"+std::to_string(slot+1)+" "+std::string(field.label),p[dynamicHostIndex(0,f)].def);
 }
 {
  // The aliases use the physical units; the stable backing values stay normalized.
  using namespace dsp;
  flt("selected_dynamic_thresholdDb","Threshold",dynamics_parameters::thresholdMin,dynamics_parameters::thresholdMax,dynamics_parameters::thresholdDefault,"dB",1);
  flt("selected_dynamic_rangeDb","Range",dynamic_parameters::rangeMin,dynamic_parameters::rangeMax,dynamic_parameters::rangeDefault,"dB",1);
  flt("selected_dynamic_attackMs","Attack",envelope_parameters::attackMin,envelope_parameters::attackMax,envelope_parameters::attackDefault,"ms",1);
  flt("selected_dynamic_releaseMs","Release",envelope_parameters::releaseMin,envelope_parameters::releaseMax,envelope_parameters::releaseDefault,"ms",1);
  flt("selected_dynamic_ratio","Ratio",dynamics_parameters::ratioMin,dynamics_parameters::ratioMax,dynamics_parameters::ratioDefault,"",2);
  flt("selected_dynamic_kneeDb","Knee",dynamics_parameters::kneeMin,dynamics_parameters::kneeMax,dynamics_parameters::kneeDefault,"dB",1);
  flag("selected_dynamic_enabled","Enable",false);
 }
 {
  using namespace dsp::limiter_parameters;
  flag("limiter_enabled","Limiter",false);
  flt("limiter_thresholdDb","Threshold",thresholdMin,thresholdMax,thresholdDefault,"dB",1);
  flt("limiter_ceilingDb","Ceiling",ceilingMin,ceilingMax,ceilingDefault,"dB",1);
  flt("limiter_releaseMs","Release",releaseMin,releaseMax,releaseDefault,"ms",0);
  flt("limiter_lookaheadMs","Lookahead",lookaheadMin,lookaheadMax,lookaheadDefault,"ms",1);
  choice("limiter_mode","Limiter Mode",{"Sample Peak","True Peak"});
  flt("limiter_channelLink","Channel Link",linkMin,linkMax,linkDefault,"",2);
 }
 // Toolbar actions (momentary: the plugin acts on a rising edge while running and clears the flag), then the
 // selected-band aliases of the per-slot extras, then the per-slot extras (HostActions.h).
 flag("act_undo","Undo",false);
 flag("act_redo","Redo",false);
 choice("ab_slot","A/B",{"A","B"});
 flag("act_ab_copy","Copy A/B",false);
 flag("act_band_add","Add Band",false);
 flag("act_band_delete","Delete Band",false);
 flag("act_band_duplicate","Duplicate Band",false);
 flag("act_band_split","Split Band",false);
 choice("split_mode","Split Type",{"L / R","M / S"});
 flag("selected_solo","Solo",false);
 flag("stereo_mono","Mono",false);
 choice("selected_dynamic_mode","Mode",{"Compress","Expand"},int(extraDefault(0)));
 choice("selected_dynamic_detector","Detect",{"Peak","RMS"},int(extraDefault(1)));
 flag("selected_dynamic_autoTiming","Auto Timing",extraDefault(2)>=.5f);
 flag("selected_dynamic_autoThreshold","Auto Threshold",extraDefault(3)>=.5f);
 choice("selected_dynamic_trigger","Trigger",{"Linked","Free"},int(extraDefault(4)));
 for(std::size_t slot=0;slot<slots;++slot)for(std::size_t f=0;f<extraFieldCount;++f){
  const auto& e=extraFields[f];
  const auto proxy=p[std::size_t(extraProxyBase)+f];
  const auto n=std::to_string(slot+1);
  p.push_back({proxy.kind,"d"+n+"_"+std::string(e.id),"D"+n+" "+std::string(e.label),"",proxy.min,proxy.max,proxy.def,proxy.decimals,proxy.choices});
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
  p.push_back({hostKind(f.kind),std::string(f.proxy),std::string(f.label),std::string(f.unit),lo,hi,f.def,f.decimals,std::move(choices),f.curve});
 };
 const auto appendSlotParameter=[&](std::size_t slot,SlotIndex field){
  const auto& f=slotFields[field];
  const auto proxy=p[std::size_t(slotProxyIndex(field))];
  const auto n=std::to_string(slot+1);
  const std::string prefix(f.prefix);
  p.push_back({proxy.kind,prefix+n+"_"+std::string(f.key),(prefix=="b"?"B":"D")+n+" "+std::string(f.label),proxy.unit,proxy.min,proxy.max,proxy.def,proxy.decimals,proxy.choices,proxy.curve});
 };
 for(int f=0;f<legacySlotCount;++f)appendSlotProxy(slotFields[f]);
 for(std::size_t slot=0;slot<slots;++slot)for(int f=0;f<legacySlotCount;++f)appendSlotParameter(slot,SlotIndex(f));
 // Graph view and chip row (HostView.h): display range, zoom window, piano snap, sketch, fullscreen, multi-select, spectrum and key guides, chip page, analyzer extras.
 choice("view_range","Range",{"±6 dB","±12 dB","±18 dB","±30 dB"},1);
 choice("view_zoom","Zoom",{"100 %","150 %","200 %","300 %","400 %","600 %","800 %"});
 flt("view_pan","Pan",0.f,1.f,.5f,"",3);
 flag("act_zoom_in","Zoom In",false);
 flag("act_zoom_out","Zoom Out",false);
 flag("view_piano","Piano Snap",false);
 flag("view_sketch","EQ Sketch",false);
 flag("view_fullscreen","Fullscreen",false);
 flag("view_multi","Multi-select",false);
 flag("view_spectrum","Spectrum",true);
 flag("view_keys","Keyboard",true);
 choice("chip_page","Band Page",{"1 - 18","7 - 24"});
 flag("act_chip_prev","Previous Bands",false);
 flag("act_chip_next","Next Bands",false);
 choice("analyzer_rta_weighting","RTA Weighting",{"Flat","A","C"});
 flt("analyzer_rta_average","RTA Average",0.f,2000.f,80.f,"ms",0);
 choice("analyzer_compare","Compare",{"Off","Reference","Difference"});
 // Scale of the note guides and the piano snap (NoteScale.h): root note and scale, Off = every semitone.
 choice("view_scale_root","Scale Root",{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"});
 choice("view_scale","Scale",{"Off","Major","Natural Minor","Harmonic Minor","Melodic Minor","Dorian","Phrygian","Lydian","Mixolydian","Locrian","Major Pentatonic","Minor Pentatonic","Blues"});
 // The open flag of the in-page dropdown lists (HostView.h ViewList): step k of 25 over 0..1.
 flt("view_list","List Open",0.f,1.f,0.f,"",0);
 appendSlotProxy(slotFields[FlatTiltSlope]);
 for(std::size_t slot=0;slot<slots;++slot)appendSlotParameter(slot,FlatTiltSlope);
 return p;
}
}

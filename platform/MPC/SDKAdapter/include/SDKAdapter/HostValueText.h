#pragma once
// Value text of the normalized (0..1) host parameters: the band fields b<N>_* and selected_*, the dynamic fields d<N>_* and the
// stereo and output fields, choices and switches included. The selected_dynamic_* aliases carry physical values and are printed as they
// are. The mapping is the engine's own (ParameterRegistry::fromNormalized, BandBinding and the PageBinding ranges).
#include <SDKAdapter/HostAdvanced.h>
#include <cstdio>
#include <string>
namespace synthyboy::mpc {
inline std::string frequencyText(double hz){
 char b[32];
 if(hz>=1000)std::snprintf(b,sizeof b,"%.2f kHz",hz/1000);
 else if(hz>=100)std::snprintf(b,sizeof b,"%.0f Hz",hz);
 else std::snprintf(b,sizeof b,"%.1f Hz",hz);
 return b;
}
inline std::string timeText(double ms){
 char b[32];
 if(ms<99.95)std::snprintf(b,sizeof b,"%.1f ms",ms);
 else if(ms<999.5)std::snprintf(b,sizeof b,"%.0f ms",ms);
 else std::snprintf(b,sizeof b,"%.2f s",ms/1000);
 return b;
}
// Text of a parameter that carries its physical value, from the unit and decimals of its table row. False without a unit.
inline bool unitValueText(double v,const std::string& unit,int decimals,bool signedRange,std::string& out){
 if(unit.empty())return false;
 if(unit=="Hz"){out=frequencyText(v);return true;}
 char b[48];
 const double shown=std::abs(v)<.5*std::pow(10.,-decimals)?0:v;   // no "-0.0"
 std::snprintf(b,sizeof b,signedRange?"%+.*f %s":"%.*f %s",decimals,shown,unit.c_str());out=b;return true;
}
// Returns false when `index` is not one of those fields: its own kind and unit give the text.
inline bool hostValueText(int index,float n,double fs,std::string& out){
 using Registry=plugin::ParameterRegistry;using Field=plugin::BandParameter;
 constexpr int fields=int(plugin::bandFieldCount);
 constexpr int selectedBand=int(pageHostBase+pageHostCount)+1;
 int bandField=-1,dynamicField=-1;
 if(index>=bandHostIndex(0,0)&&index<bandHostIndex(0,0)+int(dsp::eq_parameters::capacity)*fields)bandField=(index-bandHostIndex(0,0))%fields;
 else if(index>=selectedBand&&index<selectedBand+fields)bandField=index-selectedBand;
 else if(index>=int(pageHostBase)&&index<int(pageHostBase)+int(dynamicFieldCount))dynamicField=index-int(pageHostBase);
 else if(index>=dynamicExtraBase&&index<dynamicExtraBase+int((dsp::eq_parameters::capacity-1)*dynamicFieldCount))dynamicField=(index-dynamicExtraBase)%int(dynamicFieldCount);
 const bool physical=index>=dynamicProxyBase&&index<dynamicProxyBase+int(dynamicFieldCount);
 if(physical)dynamicField=index-dynamicProxyBase;
 char b[32];
 if(index==limiterHostBase+int(std::size(limiterHostFields))-1){std::snprintf(b,sizeof b,"%.0f %%",100*double(n));out=b;return true;}   // channel link, stored as 0..1
 // The SDK passes plain physical values for the per-band values of the advanced block.
 const auto isSlotField=[index](SlotIndex f){return index==slotProxyIndex(f)||(index>=slotBase&&index<hostParamTotal&&(index-slotBase)%int(SlotCount)==int(f));};
 if(isSlotField(FlatTiltSlope)){
  std::snprintf(b,sizeof b,"%+.1f dB/oct",double(n));out=b;return true;
 }
 // The end positions of the detector cuts switch the filter off (applyExtraHost2).
 for(const auto field:{ScHpf,ScLpf})
  if(isSlotField(field))
   if(field==ScHpf?n<=slotFields[ScHpf].lo*1.001f:n>=slotFields[ScLpf].hi*.999f){out="Off";return true;}
 if(index==advIndex(SpectralLow)||index==advIndex(SpectralHigh)){out=frequencyText(n);return true;}
 if(bandField>=0){
  const auto field=plugin::bandFields[bandField].field;
  if(const char* name=BandBinding::choiceName(field,n)){out=name;return true;}
  const auto v=Registry::fromNormalized(field,n);if(!v)return false;
  if(field==Field::Frequency){out=frequencyText(dsp::usableFrequency(fs,*v));return true;}
  std::snprintf(b,sizeof b,field==Field::Gain?"%+.1f dB":"%.2f",*v);out=b;return true;
 }
 using namespace dsp;
 const auto at=[&](double lo,double hi,const char* fmt){std::snprintf(b,sizeof b,fmt,physical?double(n):lo+double(n)*(hi-lo));out=b;return true;};
 const auto logarithmic=[&](double lo,double hi){return physical?double(n):lo*std::pow(hi/lo,double(n));};
 if(index==limiterHostBase+3||index==advIndex(SpectralAttack)||index==advIndex(SpectralRelease)){out=timeText(n);return true;}
 // Stereo and output page fields follow the dynamic ones in PageHostFields.def: width, balance, mid gain, side gain, swap, input gain, output gain, bypass, polarity.
 const int pageField=index-int(pageHostBase)-int(dynamicFieldCount);
 const auto onOff=[&]{out=n>=.5f?"On":"Off";return true;};
 if(pageField>=0&&pageField<=8&&n>=0.f&&n<=1.f){
  switch(pageField){
   case 0:return at(width_parameters::widthMin,width_parameters::widthMax,"%.0f %%");
   case 1:{const double v=balanceMin+double(n)*(balanceMax-balanceMin);
           if(v>-0.005&&v<0.005)out="C";else{std::snprintf(b,sizeof b,v<0?"L %.0f":"R %.0f",std::abs(v)*100);out=b;}return true;}
   case 2:return at(width_parameters::midGainMin,width_parameters::midGainMax,"%+.1f dB");
   case 3:return at(width_parameters::sideGainMin,width_parameters::sideGainMax,"%+.1f dB");
   case 5:return at(output_parameters::inputGainMin,output_parameters::inputGainMax,"%+.1f dB");
   case 6:return at(output_parameters::outputGainMin,output_parameters::outputGainMax,"%+.1f dB");
   default:return onOff();
  }
 }
 if(dynamicField<0||(!physical&&(n<0.f||n>1.f)))return false;
 switch(dynamicField){   // order of PageHostFields.def DYNAMIC: threshold, range, attack, release, ratio, knee, enable
  case 0:return at(dynamics_parameters::thresholdMin,dynamics_parameters::thresholdMax,"%+.1f dB");
  case 1:return at(dynamic_parameters::rangeMin,dynamic_parameters::rangeMax,"%+.1f dB");
  case 2:out=timeText(logarithmic(attackDialMin,envelope_parameters::attackMax));return true;
  case 3:out=timeText(logarithmic(releaseDialMin,envelope_parameters::releaseMax));return true;
  case 4:std::snprintf(b,sizeof b,"%.2f:1",logarithmic(dynamics_parameters::ratioMin,dynamics_parameters::ratioMax));out=b;return true;
  case 5:return at(dynamics_parameters::kneeMin,dynamics_parameters::kneeMax,"%.1f dB");
  default:return onOff();
 }
}
}

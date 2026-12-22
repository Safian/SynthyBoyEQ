#pragma once
// Physical value text of the normalized (0..1) host parameters: the band fields b<N>_* and selected_* (frequency, gain, Q)
// and the dynamic fields d<N>_* / selected_dynamic_* backing values. The mapping is the engine's own
// (ParameterRegistry::fromNormalized and the PageBinding ranges); choice and bool fields return false (SDK default text).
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
// Returns false when `index` is not a normalized numeric band or dynamic field.
inline bool hostValueText(int index,float n,double fs,std::string& out){
 using Registry=plugin::ParameterRegistry;using Field=plugin::BandParameter;
 constexpr int fields=int(plugin::bandFieldCount);
 constexpr int selectedBand=int(pageHostBase+pageHostCount)+1;
 int bandField=-1,dynamicField=-1;
 if(index>=bandHostIndex(0,0)&&index<bandHostIndex(0,0)+int(dsp::eq_parameters::capacity)*fields)bandField=(index-bandHostIndex(0,0))%fields;
 else if(index>=selectedBand&&index<selectedBand+fields)bandField=index-selectedBand;
 else if(index>=int(pageHostBase)&&index<int(pageHostBase)+int(dynamicFieldCount))dynamicField=index-int(pageHostBase);
 else if(index>=dynamicExtraBase&&index<dynamicExtraBase+int((dsp::eq_parameters::capacity-1)*dynamicFieldCount))dynamicField=(index-dynamicExtraBase)%int(dynamicFieldCount);
 else if(index>=dynamicProxyBase&&index<dynamicProxyBase+int(dynamicFieldCount))dynamicField=index-dynamicProxyBase;
 char b[32];
 if(index>=slotProxyIndex(FlatTiltSlope)&&index<completeHostParamTotal){
  // The SDK passes plain physical values for these appended parameters.
  std::snprintf(b,sizeof b,"%+.1f dB/oct",double(n));out=b;return true;
 }
 if(bandField>=0){
  const auto field=plugin::bandFields[bandField].field;
  if(field!=Field::Frequency&&field!=Field::Gain&&field!=Field::Q)return false;
  const auto v=Registry::fromNormalized(field,n,fs);if(!v)return false;
  if(field==Field::Frequency){out=frequencyText(*v);return true;}
  std::snprintf(b,sizeof b,field==Field::Gain?"%+.1f dB":"%.2f",*v);out=b;return true;
 }
 using namespace dsp;
 const auto at=[&](double lo,double hi,const char* fmt){std::snprintf(b,sizeof b,fmt,lo+double(n)*(hi-lo));out=b;return true;};
 // Stereo and output page fields follow the dynamic ones in PageHostFields.def: width, balance, mid gain, side gain, swap, input gain, output gain, bypass, polarity.
 const int pageField=index-int(pageHostBase)-int(dynamicFieldCount);
 if(pageField>=0&&pageField<=6&&n>=0.f&&n<=1.f){
  switch(pageField){
   case 0:return at(width_parameters::widthMin,width_parameters::widthMax,"%.0f %%");
   case 1:{const double v=balanceMin+double(n)*(balanceMax-balanceMin);
           if(v>-0.005&&v<0.005)out="C";else{std::snprintf(b,sizeof b,v<0?"L %.0f":"R %.0f",std::abs(v)*100);out=b;}return true;}
   case 2:return at(width_parameters::midGainMin,width_parameters::midGainMax,"%+.1f dB");
   case 3:return at(width_parameters::sideGainMin,width_parameters::sideGainMax,"%+.1f dB");
   case 5:return at(output_parameters::inputGainMin,output_parameters::inputGainMax,"%+.1f dB");
   case 6:return at(output_parameters::outputGainMin,output_parameters::outputGainMax,"%+.1f dB");
   default:return false;
  }
 }
 if(dynamicField<0||n<0.f||n>1.f)return false;
 switch(dynamicField){   // order of PageHostFields.def DYNAMIC: threshold, range, attack, release, ratio, knee, enable
  case 0:return at(dynamics_parameters::thresholdMin,dynamics_parameters::thresholdMax,"%+.1f dB");
  case 1:return at(dynamic_parameters::rangeMin,dynamic_parameters::rangeMax,"%+.1f dB");
  case 2:return at(envelope_parameters::attackMin,envelope_parameters::attackMax,"%.1f ms");
  case 3:return at(envelope_parameters::releaseMin,envelope_parameters::releaseMax,"%.0f ms");
  case 4:return at(dynamics_parameters::ratioMin,dynamics_parameters::ratioMax,"%.2f:1");
  case 5:return at(dynamics_parameters::kneeMin,dynamics_parameters::kneeMax,"%.1f dB");
  default:return false;
 }
}
}

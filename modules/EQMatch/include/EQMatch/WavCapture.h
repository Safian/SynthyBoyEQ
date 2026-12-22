#pragma once
#include <EQMatch/EQMatch.h>
#include <EQMatch/DecodedCapture.h>
#include <array>
#include <istream>
#include <cstring>
namespace synthyboy::dsp {
// Offline-only selected-channel RIFF/WAVE import. PCM8/16/24/32 and IEEE float32/64.
// Strict same-rate by default; opt-in bounded windowed-sinc conversion.
// Failed parsing/capture leaves the existing session unchanged.
namespace wav_detail {
 inline std::uint16_t u16(const unsigned char* b)noexcept{return std::uint16_t(b[0])|(std::uint16_t(b[1])<<8);}
 inline std::uint32_t u32(const unsigned char* b)noexcept{return std::uint32_t(b[0])|(std::uint32_t(b[1])<<8)|(std::uint32_t(b[2])<<16)|(std::uint32_t(b[3])<<24);}
 inline bool read(std::istream& in,unsigned char* b,std::size_t n){return static_cast<bool>(in.read(reinterpret_cast<char*>(b),static_cast<std::streamsize>(n)));}
 inline bool skip(std::istream& in,std::uint32_t n){std::array<unsigned char,4096> scratch{};while(n){const auto step=std::min<std::uint32_t>(n,scratch.size());if(!read(in,scratch.data(),step))return false;n-=step;}return true;}
 inline bool tag(const unsigned char* b,const char* s)noexcept{return std::memcmp(b,s,4)==0;}
 inline float sample(const unsigned char* b,unsigned bytes,unsigned kind)noexcept{
  std::uint64_t raw=0;for(unsigned i=0;i<bytes;++i)raw|=std::uint64_t(b[i])<<(8*i);
  static_assert(sizeof(float)==4&&sizeof(double)==8&&std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559,"IEEE WAV decoding requires IEEE-754");
  if(kind==3){if(bytes==4){const auto bits=static_cast<std::uint32_t>(raw);float x;std::memcpy(&x,&bits,4);return x;}double x;std::memcpy(&x,&raw,8);return std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max()?static_cast<float>(x):std::numeric_limits<float>::quiet_NaN();}
  if(bytes==1)return (static_cast<int>(raw)-128)/128.f;
  const std::int64_t scale=std::int64_t{1}<<(bytes*8-1);const auto signedValue=static_cast<std::int64_t>(raw)-(raw>=static_cast<std::uint64_t>(scale)?2*scale:0);return static_cast<float>(static_cast<double>(signedValue)/scale);
 }
 using offline_capture::resample; // compatibility for existing offline tests

}
inline bool captureWav(MatchCaptureSession& session,CaptureRole role,std::istream& in,unsigned channel,std::size_t fft=2048,std::size_t hop=1024,WindowFunction window=WindowFunction::Hann,bool allowResampling=false){
 using namespace wav_detail;
 if(!offline_capture::validRequest(session,role,fft,hop))return false;
 try {
  std::array<unsigned char,16> b{};
  if(!read(in,b.data(),12)||!tag(b.data(),"RIFF")||!tag(b.data()+8,"WAVE"))return false;
  auto riff=u32(b.data()+4);constexpr auto maxRiff=offline_capture::maxFileBytes;
  if(riff<4||riff>maxRiff)return false;
  std::uint32_t remaining=riff-4;unsigned channels=0,bytes=0,align=0,kind=0,sourceRate=0;bool format=false,data=false;
  offline_capture::CaptureTransaction capture(session,role,fft,hop,window);
  std::array<unsigned char,4096*16> raw{};std::vector<float> resampleInput;std::array<float,4096> pcm{};
  while(remaining){
   if(remaining<8||!read(in,b.data(),8))return false;
   remaining-=8;const auto size=u32(b.data()+4);if(size>remaining||((size&1)&&size==remaining))return false;
   if(tag(b.data(),"fmt ")){
    if(format||data||size<16||!read(in,b.data(),16))return false;
    kind=u16(b.data());channels=u16(b.data()+2);const auto rate=u32(b.data()+4),byteRate=u32(b.data()+8);align=u16(b.data()+12);const auto bits=u16(b.data()+14);bytes=bits/8;
    sourceRate=rate;
    if(!((kind==1&&(bits==8||bits==16||bits==24||bits==32))||(kind==3&&(bits==32||bits==64)))||(channels!=1&&channels!=2)||channel>=channels||rate<8000||rate>768000||(!allowResampling&&rate!=session.sampleRate())||align!=channels*bytes||std::uint64_t(rate)*align!=byteRate||!skip(in,size-16))return false;
    format=true;
   }else if(tag(b.data(),"data")){
    if(!format||data||!align||size%align||!size)return false;
    const bool convert=sourceRate!=session.sampleRate();if(convert){const double ratio=session.sampleRate()/sourceRate;if(ratio<.125||ratio>8||size/align>offline_capture::maxDecodedSamples||size/align*ratio>offline_capture::maxDecodedSamples)return false;resampleInput.reserve(size/align);}else if(size/align<fft)return false;
    data=true;std::uint32_t frames=size/align;
    while(frames){const auto n=std::min<std::uint32_t>(frames,pcm.size());if(!read(in,raw.data(),n*align))return false;
     for(std::size_t k=0;k<n;++k){pcm[k]=sample(raw.data()+k*align+channel*bytes,bytes,kind);if(!std::isfinite(pcm[k]))return false;}
     if(convert){resampleInput.insert(resampleInput.end(),pcm.begin(),pcm.begin()+n);frames-=n;continue;}
     if(!capture.push(pcm.data(),n))return false;
     frames-=n;
    }
   }else if(!skip(in,size))return false;
   if((size&1)&&!skip(in,1))return false;
   remaining-=size+(size&1);
  }
  if(!data)return false;
  if(!resampleInput.empty()){
   auto converted=resample(resampleInput,sourceRate,session.sampleRate());if(!converted||converted->size()<fft)return false;
   if(!capture.push(converted->data(),converted->size()))return false;
  }
  return capture.finish(session);
 }catch(const std::exception&){return false;}
}
}

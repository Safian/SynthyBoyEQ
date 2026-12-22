#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace synthyboy::mpc {
// The pinned SDK applies known parameters as it reads them. Check the full
// MPCP envelope before calling it so a truncated tail cannot apply a prefix.
template<class Visit>
inline bool validSdkChunk(const void* ptr,std::size_t size,Visit visit) {
 if(!ptr||size<12||std::memcmp(ptr,"MPCP",4)!=0)return false;
 const auto* cursor=static_cast<const std::uint8_t*>(ptr)+4;
 std::size_t remaining=size-4;
 const auto word=[&](std::uint32_t& result){
  if(remaining<4)return false;
  result=std::uint32_t(cursor[0])|(std::uint32_t(cursor[1])<<8)|
         (std::uint32_t(cursor[2])<<16)|(std::uint32_t(cursor[3])<<24);
  cursor+=4;remaining-=4;
  return true;
 };
 const auto finiteFloat=[&]{
  std::uint32_t bits=0;
  if(!word(bits))return false;
  float value;
  static_assert(sizeof value==sizeof bits);
  std::memcpy(&value,&bits,sizeof value);
  return std::isfinite(value);
 };
 std::uint32_t version=0,count=0;
 if(!word(version)||!word(count)||(version!=1&&version!=2))return false;
 const auto valueBytes=version==1?4u:8u;
 if(count>remaining/(1+valueBytes))return false;
 for(std::uint32_t i=0;i<count;++i){
  if(!remaining)return false;
  const auto idLength=*cursor++;--remaining;
  if(idLength>remaining)return false;
  const std::string_view id(reinterpret_cast<const char*>(cursor),idLength);
  cursor+=idLength;remaining-=idLength;
  const auto* values=cursor;
  if(!finiteFloat()||(version==2&&!finiteFloat()))return false;
  visit(id,values,valueBytes);
 }
 // Version 1 also exists without an extra-state size trailer.
 if(!remaining)return version==1;
 std::uint32_t extraSize=0;
 return word(extraSize)&&extraSize==remaining;
}
}

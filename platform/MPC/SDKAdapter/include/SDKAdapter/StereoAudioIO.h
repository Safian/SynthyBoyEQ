#pragma once
#include <PresetManager/PresetManager.h>
#include <algorithm>
#include <vector>
#include <cstdint>
#include <limits>

namespace synthyboy::mpc {
// Host-independent planar float stereo bridge. Prepare on a stopped endpoint.
// Supports disjoint buffers, exact in-place buffers and swapped channel aliases.
// Partial overlaps are rejected before processing; host must provide valid spans.
class StereoAudioIO {
 std::vector<float> left_,right_;
 static bool overlap(const float* a,const float* b,std::size_t n) noexcept {
  if(!a||!b||!n)return false;
  const auto x=reinterpret_cast<std::uintptr_t>(a),y=reinterpret_cast<std::uintptr_t>(b);
  return (x>y?x-y:y-x)<n*sizeof(float);
 }
public:
 bool prepare(std::size_t frames){
  if(!frames||frames>1048576)return false;
  std::vector<float> l(frames),r(frames);
  left_.swap(l);right_.swap(r);return true;
 }
 std::size_t capacity()const noexcept{return left_.size();}
 template<class Engine>
 bool process(Engine& engine,const float* const* inputs,int numInputs,float* const* outputs,int numOutputs,int frames) noexcept {
  if(frames<0||numInputs!=2||numOutputs!=2)return false;
  if(!frames)return true;
  if(!inputs||!outputs||!inputs[0]||!inputs[1]||!outputs[0]||!outputs[1]||!capacity())return false;
  const auto n=static_cast<std::size_t>(frames);
  if(n>std::numeric_limits<std::size_t>::max()/sizeof(float))return false;
  if(overlap(outputs[0],outputs[1],n))return false;
  for(int i=0;i<2;++i)for(int j=0;j<2;++j)
   if(inputs[i]!=outputs[j]&&overlap(inputs[i],outputs[j],n))return false;
  for(std::size_t offset=0;offset<n;){
   const auto count=std::min(capacity(),n-offset);
   // Copy both inputs before writing either output; no alias corruption.
   std::copy_n(inputs[0]+offset,count,left_.data());
   std::copy_n(inputs[1]+offset,count,right_.data());
   if(!engine.process(left_.data(),right_.data(),count)){
    // Do not leak a partially processed block or stale scratch data.
    std::fill_n(outputs[0]+offset,n-offset,0.f);
    std::fill_n(outputs[1]+offset,n-offset,0.f);
    return false;
   }
   std::copy_n(left_.data(),count,outputs[0]+offset);
   std::copy_n(right_.data(),count,outputs[1]+offset);
   offset+=count;
  }
  return true;
 }
};
}

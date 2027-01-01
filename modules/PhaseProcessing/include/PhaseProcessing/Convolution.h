#pragma once
#include <FFT/FFT.h>
#include <ParameterSmoother/ParameterSmoother.h>
#include <array>
#include <vector>
#include <complex>
#include <cmath>
#include <cstddef>
#include <algorithm>
#include <utility>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif
// Streaming FIR convolution in three parts: a direct head, 64-sample blocks up to tap 1024 and 512-sample blocks behind.
// Both block parts are overlap-save, so an output block depends on the input spectra and the filter only.
namespace synthyboy::dsp {
inline constexpr std::size_t firHeadTaps=64,firTailBlock=512,firMaxTaps=16383;

// One prepared filter. Built on the control thread, immutable while a convolver reads it.
class FIRKernel {
 friend class PartitionedConvolver;
 using Complex=std::complex<float>;
 static constexpr std::size_t tailStart=2*firTailBlock;
 std::vector<float> h_;
 std::array<float,firHeadTaps> head_{};
 std::vector<Complex> small_,large_;
 std::size_t smallParts_=0,largeParts_=0;

 static std::vector<Complex> transform(const std::vector<float>& h,std::size_t first,std::size_t end,std::size_t block){
  const std::size_t parts=end>first?(end-first+block-1)/block:0;
  std::vector<Complex> out(parts*(block+1)),packed(block);
  RealFFT32 fft(2*block);
  for(std::size_t p=0;p<parts;++p){
   std::fill(packed.begin(),packed.end(),Complex{});
   auto* samples=reinterpret_cast<float*>(packed.data());
   const auto from=first+p*block;
   std::copy(h.begin()+from,h.begin()+std::min(end,from+block),samples);
   fft.forward(packed.data(),out.data()+p*(block+1));
  }
  return out;
 }
public:
 bool replace(std::vector<float> h){
  if(h.empty()||h.size()>firMaxTaps)return false;
  for(float c:h)if(!std::isfinite(c))return false;
  auto small=transform(h,firHeadTaps,std::min(h.size(),tailStart),firHeadTaps);
  auto large=transform(h,tailStart,h.size(),firTailBlock);
  head_.fill(0.f);std::copy_n(h.begin(),std::min(h.size(),firHeadTaps),head_.begin());
  smallParts_=small.size()/(firHeadTaps+1);largeParts_=large.size()/(firTailBlock+1);
  small_=std::move(small);large_=std::move(large);h_=std::move(h);
  return true;
 }
 const std::vector<float>& coefficients()const noexcept{return h_;}
};

// LeftRight: kernel 0 on left, 1 on right. MidSide: 0 on mid, 1 on side. Matrix: LL, LR, RL, RR. A null kernel is silent.
enum class FIRBasis {LeftRight,MidSide,Matrix};
struct FIRFilter {FIRBasis basis=FIRBasis::LeftRight;std::array<const FIRKernel*,4> kernel{};};

// The input history and everything that runs over it. Filters are only read, so a second one is valid on the same history
// at once. An exchange starts at a tail block boundary, computes the new tail for one block and then ramps the outputs:
// at most 2*firTailBlock samples pass before the ramp, at most firHeadTaps without a tail.
class PartitionedConvolver {
 using Complex=std::complex<float>;
 static constexpr std::size_t head=firHeadTaps,block=firTailBlock,smallBins=head+1,largeBins=block+1,slices=block/head,tailStart=2*block;
 // Relative work of the tail units: a multiplication by one kernel part, one with a mid or side input, one by two kernel
 // parts, and a transform.
 static constexpr std::size_t macCost=4,midSideCost=5,matrixCost=8,transformCost=34;
 enum class State {Idle,Armed,Preparing,Ramping};
 using Pair=std::array<double,2>;

 RealFFT32 smallFft_{2*head},largeFft_{2*block};
 std::size_t taps_=0,channels_=0,smallParts_=0,largeParts_=0;
 std::array<FIRFilter,2> filter_{};
 std::size_t active_=0,ramp_=0,rampDone_=0;
 State state_=State::Idle;
 std::array<std::array<float,2*head>,4> ring_{};          // left, right, left+right, left-right; mirrored, newest first
 std::array<std::array<float,2*head>,2> smallIn_{};       // two blocks per channel
 std::array<std::vector<Complex>,2> smallHistory_,largeHistory_;
 std::array<std::vector<float>,2> tailIn_;                 // three blocks per channel
 std::array<std::array<std::array<float,head>,2>,2> smallOut_{};
 std::array<std::array<std::vector<float>,2>,2> playing_,ready_;
 std::array<std::array<std::vector<Complex>,2>,2> sum_;
 std::array<Complex,head> smallPacked_{};
 std::array<std::array<Complex,smallBins>,2> smallSum_{};
 std::vector<Complex> packed_;
 std::size_t pos_=0,ringPos_=0,smallBlock_=0,smallRow_=0,tailPos_=0,tailBlock_=0,largeRow_=0;
 // The tail job of one block: its filter slots, the next unit and the work done, spread over the slices.
 std::size_t jobMask_=0,unit_=0,units_=0,slice_=0,done_=0,total_=0;
 // Tail blocks between two heavy moments of another stage (see yieldEvery), 0 for none, and the tail block since the last one.
 std::size_t yield_=0,period_=0;
 bool dirty_=false;

 static float clean(double x)noexcept{return std::isfinite(x)&&std::abs(x)<=1e15?static_cast<float>(x):0.f;}
 static float dot(const float* h,const float* x)noexcept{
#if defined(__ARM_NEON) || defined(__aarch64__)
  float32x4_t a=vdupq_n_f32(0.f),b=a;
  for(std::size_t i=0;i<head;i+=8){a=vmlaq_f32(a,vld1q_f32(h+i),vld1q_f32(x+i));b=vmlaq_f32(b,vld1q_f32(h+i+4),vld1q_f32(x+i+4));}
  a=vaddq_f32(a,b);
  const float32x2_t sum=vadd_f32(vget_low_f32(a),vget_high_f32(a));
  return vget_lane_f32(vpadd_f32(sum,sum),0);
#else
  float a=0.f,b=0.f,c=0.f,d=0.f;
  for(std::size_t i=0;i<head;i+=4){a+=h[i]*x[i];b+=h[i+1]*x[i+1];c+=h[i+2]*x[i+2];d+=h[i+3]*x[i+3];}
  return (a+b)+(c+d);
#endif
 }
 // out += h * (a + Sign*b)
 template<int Sign>
 static void multiply(Complex* out,const Complex* h,const Complex* a,const Complex* b,std::size_t bins)noexcept{
  std::size_t k=0;
#if defined(__ARM_NEON) || defined(__aarch64__)
  const auto* hf=reinterpret_cast<const float*>(h);const auto* af=reinterpret_cast<const float*>(a);
  const auto* bf=reinterpret_cast<const float*>(b);auto* of=reinterpret_cast<float*>(out);
  for(;k+4<=bins;k+=4){
   const auto c=vld2q_f32(hf+2*k);auto x=vld2q_f32(af+2*k);auto acc=vld2q_f32(of+2*k);
   if constexpr(Sign!=0){
    const auto y=vld2q_f32(bf+2*k);
    for(int i=0;i<2;++i)x.val[i]=Sign>0?vaddq_f32(x.val[i],y.val[i]):vsubq_f32(x.val[i],y.val[i]);
   }
   acc.val[0]=vmlsq_f32(vmlaq_f32(acc.val[0],c.val[0],x.val[0]),c.val[1],x.val[1]);
   acc.val[1]=vmlaq_f32(vmlaq_f32(acc.val[1],c.val[0],x.val[1]),c.val[1],x.val[0]);
   vst2q_f32(of+2*k,acc);
  }
#endif
  for(;k<bins;++k){
   Complex x=a[k];if constexpr(Sign>0)x+=b[k];if constexpr(Sign<0)x-=b[k];
   out[k]+=Complex{h[k].real()*x.real()-h[k].imag()*x.imag(),h[k].real()*x.imag()+h[k].imag()*x.real()};
  }
 }
 // One partition of one output. Rows hold the input spectra that belong to this partition.
 static void accumulate(const FIRFilter& f,std::size_t out,std::size_t part,bool large,Complex* sum,const Complex* left,const Complex* right)noexcept{
  const std::size_t bins=large?largeBins:smallBins;
  const auto spectrum=[&](std::size_t i)->const Complex*{
   const FIRKernel* k=f.kernel[i];
   if(!k||part>=(large?k->largeParts_:k->smallParts_))return nullptr;
   return (large?k->large_:k->small_).data()+part*bins;
  };
  if(f.basis==FIRBasis::Matrix){
   if(const auto* h=spectrum(2*out))multiply<0>(sum,h,left,nullptr,bins);
   if(const auto* h=spectrum(2*out+1))multiply<0>(sum,h,right,nullptr,bins);
  }else if(const auto* h=spectrum(out)){
   if(f.basis==FIRBasis::LeftRight)multiply<0>(sum,h,out?right:left,nullptr,bins);
   else if(out)multiply<-1>(sum,h,left,right,bins);
   else multiply<1>(sum,h,left,right,bins);
  }
 }
 // Mid and side sums become left and right. The inputs were not halved.
 static void unfold(Complex* mid,Complex* side,std::size_t bins)noexcept{
  for(std::size_t k=0;k<bins;++k){const auto m=mid[k],s=side[k];mid[k]=.5f*(m+s);side[k]=.5f*(m-s);}
 }
 Pair output(std::size_t slot)const noexcept{
  const FIRFilter& f=filter_[slot];
  const auto direct=[&](std::size_t kernel,std::size_t ring)noexcept{
   const FIRKernel* k=f.kernel[kernel];return k?dot(k->head_.data(),ring_[ring].data()+ringPos_):0.f;
  };
  Pair y{};
  switch(f.basis){
  case FIRBasis::LeftRight:y={direct(0,0),direct(1,1)};break;
  case FIRBasis::MidSide:{const float m=direct(0,2),s=direct(1,3);y={.5f*(m+s),.5f*(m-s)};break;}
  case FIRBasis::Matrix:y={direct(0,0)+direct(1,1),direct(2,0)+direct(3,1)};break;
  }
  for(std::size_t c=0;c<2;++c){
   y[c]+=smallOut_[slot][c][pos_];
   if(largeParts_)y[c]+=playing_[slot][c][tailPos_+pos_];
  }
  return y;
 }
 void small()noexcept{
  const std::size_t previous=smallBlock_^1;
  smallRow_=(smallRow_+1)%smallParts_;
  for(std::size_t c=0;c<channels_;++c){
   auto* samples=reinterpret_cast<float*>(smallPacked_.data());
   std::copy_n(smallIn_[c].data()+previous*head,head,samples);
   std::copy_n(smallIn_[c].data()+smallBlock_*head,head,samples+head);
   smallFft_.forward(smallPacked_.data(),smallHistory_[c].data()+smallRow_*smallBins);
  }
  const std::size_t right=channels_>1;
  for(std::size_t slot=0;slot<2;++slot){
   if(slot!=active_&&state_!=State::Ramping)continue;
   for(std::size_t out=0;out<channels_;++out){
    smallSum_[out].fill({});
    for(std::size_t p=0,row=smallRow_;p<smallParts_;++p,row=row?row-1:smallParts_-1)
     accumulate(filter_[slot],out,p,false,smallSum_[out].data(),smallHistory_[0].data()+row*smallBins,smallHistory_[right].data()+row*smallBins);
   }
   if(filter_[slot].basis==FIRBasis::MidSide)unfold(smallSum_[0].data(),smallSum_[1].data(),smallBins);
   for(std::size_t out=0;out<channels_;++out){
    smallFft_.inverse(smallSum_[out].data(),smallPacked_.data());
    std::copy_n(reinterpret_cast<const float*>(smallPacked_.data())+head,head,smallOut_[slot][out].data());
   }
  }
 }
 // Units in order: the forward transforms, every multiplication, the inverse transforms.
 std::size_t jobSlot(std::size_t index)const noexcept{return jobMask_==3?index:jobMask_>>1;}
 std::size_t cost(std::size_t unit)const noexcept{
  if(unit<channels_)return transformCost;
  unit-=channels_;
  const std::size_t perSlot=channels_*largeParts_,macs=(jobMask_==3?2:1)*perSlot;
  if(unit>=macs)return transformCost;
  const auto basis=filter_[jobSlot(unit/perSlot)].basis;
  return basis==FIRBasis::Matrix?matrixCost:basis==FIRBasis::MidSide?midSideCost:macCost;
 }
 void run(std::size_t unit)noexcept{
  if(unit<channels_){
   const std::size_t complete=(tailBlock_+2)%3,previous=(tailBlock_+1)%3;
   auto* samples=reinterpret_cast<float*>(packed_.data());
   std::copy_n(tailIn_[unit].data()+previous*block,block,samples);
   std::copy_n(tailIn_[unit].data()+complete*block,block,samples+block);
   largeFft_.forward(packed_.data(),largeHistory_[unit].data()+largeRow_*largeBins);
   return;
  }
  unit-=channels_;
  const std::size_t perSlot=channels_*largeParts_,macs=(jobMask_==3?2:1)*perSlot,right=channels_>1;
  if(unit<macs){
   const std::size_t slot=jobSlot(unit/perSlot),out=unit%perSlot/largeParts_,p=unit%largeParts_,row=(largeRow_+largeParts_-p)%largeParts_;
   auto& sum=sum_[slot][out];
   if(p==0)std::fill(sum.begin(),sum.end(),Complex{});
   accumulate(filter_[slot],out,p,true,sum.data(),largeHistory_[0].data()+row*largeBins,largeHistory_[right].data()+row*largeBins);
   return;
  }
  unit-=macs;
  const std::size_t slot=jobSlot(unit/channels_),out=unit%channels_;
  if(out==0&&filter_[slot].basis==FIRBasis::MidSide)unfold(sum_[slot][0].data(),sum_[slot][1].data(),largeBins);
  largeFft_.inverse(sum_[slot][out].data(),packed_.data());
  std::copy_n(reinterpret_cast<const float*>(packed_.data())+block,block,ready_[slot][out].data());
 }
 void startPeriod()noexcept{
  for(std::size_t slot=0;slot<2;++slot)if(jobMask_&(1u<<slot))for(std::size_t c=0;c<channels_;++c)playing_[slot][c].swap(ready_[slot][c]);
  if(state_==State::Preparing)state_=State::Ramping;
  else if(state_==State::Armed)state_=State::Preparing;
  if(yield_)period_=(period_+1)%yield_;
  tailBlock_=(tailBlock_+1)%3;
  largeRow_=(largeRow_+1)%largeParts_;
  jobMask_=1u<<active_;
  if(state_==State::Preparing)jobMask_=3;
  // The old filter is needed for the next block only if the ramp reaches into it.
  else if(state_==State::Ramping)jobMask_=ramp_-rampDone_>block?3:1u<<(active_^1);
  unit_=slice_=done_=total_=0;
  units_=channels_+(jobMask_==3?2:1)*channels_*(largeParts_+1);
  for(std::size_t i=0;i<units_;++i)total_+=cost(i);
 }
 void work()noexcept{
  // The slices that take part: all of them, but not the two after a heavy moment nor the last one before it.
  const std::size_t first=yield_&&period_==0?2:0,end=yield_&&period_+1==yield_?slices-1:slices;
  const std::size_t target=slice_<first?0:total_*(std::min(slice_+1,end)-first)/(end-first);
  while(unit_<units_){
   const std::size_t c=cost(unit_);
   if(slice_+1<slices&&done_+c/2>target)break;
   run(unit_++);done_+=c;
  }
  ++slice_;
 }
 void boundary()noexcept{
  if(largeParts_){
   tailPos_=(tailPos_+head)%block;
   if(!tailPos_)startPeriod();
  }else if(state_==State::Armed)state_=State::Ramping;
  if(smallParts_)small();
  smallBlock_^=1;
  if(largeParts_)work();
 }
public:
 // Control owner, stopped. Filters given later may be shorter than taps, not longer.
 bool prepare(std::size_t taps,std::size_t channels=2){
  if(!taps||taps>firMaxTaps||channels<1||channels>2)return false;
  taps_=taps;channels_=channels;
  smallParts_=taps>head?(std::min(taps,tailStart)-head+head-1)/head:0;
  largeParts_=taps>tailStart?(taps-tailStart+block-1)/block:0;
  for(std::size_t c=0;c<2;++c){
   const bool used=c<channels;
   smallHistory_[c].assign(used?smallParts_*smallBins:0,{});
   largeHistory_[c].assign(used?largeParts_*largeBins:0,{});
   tailIn_[c].assign(used&&largeParts_?3*block:0,0.f);
  }
  for(std::size_t slot=0;slot<2;++slot)for(std::size_t c=0;c<2;++c){
   playing_[slot][c].assign(largeParts_?block:0,0.f);ready_[slot][c].assign(largeParts_?block:0,0.f);
   sum_[slot][c].assign(largeParts_?largeBins:0,{});
  }
  packed_.assign(largeParts_?block:0,{});
  filter_={};active_=0;state_=State::Idle;dirty_=true;yield_=0;reset();
  return true;
 }
 // Control owner, stopped, after prepare. Another stage does a large piece of work whenever this many samples have passed since the
 // last reset of both: the tail then leaves the slices around that moment to it. The output is the same.
 void yieldEvery(std::size_t samples)noexcept{yield_=samples%block==0?samples/block:0;period_=0;}
 bool fits(const FIRFilter& f)const noexcept{
  for(const auto* k:f.kernel)if(k&&k->h_.size()>taps_)return false;
  return true;
 }
 // Stopped: replace the filter without a ramp. The kernels stay owned by the caller and outlive their use.
 bool set(const FIRFilter& f)noexcept{if(!fits(f))return false;filter_[active_]=f;state_=State::Idle;jobMask_=units_=unit_=0;return true;}
 // Audio owner. Refused while an earlier exchange runs.
 bool exchange(const FIRFilter& f,std::size_t ramp)noexcept{
  if(state_!=State::Idle||!fits(f))return false;
  const std::size_t next=active_^1;
  filter_[next]=f;ramp_=std::max<std::size_t>(1,ramp);rampDone_=0;state_=State::Armed;
  for(auto& out:smallOut_[next])out.fill(0.f);
  return true;
 }
 bool exchanging()const noexcept{return state_!=State::Idle;}
 bool ramping()const noexcept{return state_==State::Ramping;}
 // Samples that are processed before the state of an exchange can change; a ramp may end earlier.
 std::size_t untilBoundary()const noexcept{return head-pos_;}
 // Completes a running exchange and clears the history.
 void reset()noexcept{
  if(state_!=State::Idle){active_^=1;state_=State::Idle;}
  pos_=ringPos_=smallBlock_=smallRow_=tailPos_=tailBlock_=largeRow_=0;
  jobMask_=unit_=units_=slice_=done_=total_=period_=0;
  if(!dirty_)return;   // already silent; a run of invalid samples resets at every sample
  dirty_=false;
  ring_={};smallIn_={};smallOut_={};
  for(std::size_t c=0;c<2;++c){
   std::fill(smallHistory_[c].begin(),smallHistory_[c].end(),Complex{});
   std::fill(largeHistory_[c].begin(),largeHistory_[c].end(),Complex{});
   std::fill(tailIn_[c].begin(),tailIn_[c].end(),0.f);
   for(std::size_t slot=0;slot<2;++slot){std::fill(playing_[slot][c].begin(),playing_[slot][c].end(),0.f);std::fill(ready_[slot][c].begin(),ready_[slot][c].end(),0.f);}
  }
 }
 // One stereo sample. Non-finite input and input above 1e15 count as silence.
 void process(double& l,double& r)noexcept{
  const float x=clean(l),y=clean(r);
  dirty_=dirty_||x!=0.f||y!=0.f;
  ringPos_=ringPos_?ringPos_-1:head-1;
  const std::array<float,4> in{x,y,x+y,x-y};
  for(std::size_t i=0;i<in.size();++i)ring_[i][ringPos_]=ring_[i][ringPos_+head]=in[i];
  for(std::size_t c=0;c<channels_;++c){
   smallIn_[c][smallBlock_*head+pos_]=in[c];
   if(largeParts_)tailIn_[c][tailBlock_*block+tailPos_+pos_]=in[c];
  }
  Pair out=output(active_);
  if(state_==State::Ramping){
   const Pair to=output(active_^1);
   const double mix=fadeShape(static_cast<double>(++rampDone_)/static_cast<double>(ramp_));
   for(std::size_t c=0;c<2;++c)out[c]+=(to[c]-out[c])*mix;
   if(rampDone_==ramp_){active_^=1;state_=State::Idle;}
  }
  l=std::isfinite(out[0])?out[0]:0.;r=std::isfinite(out[1])?out[1]:0.;
  if(++pos_==head){pos_=0;boundary();}
 }
};
}

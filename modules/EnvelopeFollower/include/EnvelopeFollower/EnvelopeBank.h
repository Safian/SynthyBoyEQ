#pragma once
#include <EnvelopeFollower/EnvelopeFollower.h>
#include <EnvelopeFollower/Quad.h>
#include <cstddef>
namespace synthyboy::dsp {
// Four envelopes with the settings of one EnvelopeFollower, advanced together. Single precision with a compensation term
// (Kahan summation): the small steps of a long release would be lost in a plain single-precision state.
class EnvelopeBank {
public:
 static constexpr std::size_t lanes=4;
 struct Value {double state=0,sustained=0;};
private:
 struct Sum {
  alignas(16) float high[lanes]{},low[lanes]{};
  double value(std::size_t lane) const noexcept {return double(high[lane])+low[lane];}
  void set(std::size_t lane,double x) noexcept {high[lane]=float(x);low[lane]=float(x-high[lane]);}
 };
 struct Running {
  Quad high,low;
  static Running of(const Sum& s) noexcept {return {Quad::load(s.high),Quad::load(s.low)};}
  // The part `k` of the way to `target`.
  void approach(Quad target,Quad k) noexcept {const Quad step=k*(target-high)+low,sum=high+step;low=step-(sum-high);high=sum;}
  void store(Sum& s) const noexcept {
   const Quad tiny=Quad::of(1e-30f),zero=Quad::of(0);
   Quad::above(high,tiny,high,zero).store(s.high);Quad::above(high,tiny,low,zero).store(s.low);
  }
 };
 static Running larger(const Running& a,const Running& b) noexcept {return {Quad::above(b.high,a.high,b.high,a.high),Quad::above(b.high,a.high,b.low,a.low)};}
 Sum state_{},sustained_{};float attack_=1,release_=1,fast_=1,slow_=1;bool automatic_=false;
public:
 void configure(const EnvelopeFollower& like) noexcept {const auto t=like.steps();attack_=float(t.attack);release_=float(t.release);fast_=float(t.fast);slow_=float(t.slow);automatic_=like.automatic();}
 void reset() noexcept {state_={};sustained_={};}
 bool automatic() const noexcept {return automatic_;}
 Value value(std::size_t lane) const noexcept {return {state_.value(lane),sustained_.value(lane)};}
 double level(std::size_t lane) const noexcept {return std::max(state_.value(lane),sustained_.value(lane));}
 void set(std::size_t lane,Value v) noexcept {state_.set(lane,v.state);sustained_.set(lane,v.sustained);}
 // `in` holds n samples of the four lanes, finite and not negative.
 void run(const float* in,std::size_t n) noexcept {
  const Quad attack=Quad::of(attack_),release=Quad::of(release_);auto state=Running::of(state_);
  if(!automatic_){
   for(std::size_t i=0;i<n;++i){const Quad x=Quad::load(in+4*i);state.approach(x,Quad::above(x,state.high,attack,release));}
   state.store(state_);return;
  }
  const Quad fast=Quad::of(fast_),slow=Quad::of(slow_),rise=Quad::of(float(envelope_parameters::autoRiseRatio));auto sustained=Running::of(sustained_);
  for(std::size_t i=0;i<n;++i){
   const Quad x=Quad::load(in+4*i);const auto level=larger(state,sustained);
   state={Quad::above(x,level.high,level.high,state.high),Quad::above(x,level.high,level.low,state.low)};
   state.approach(x,Quad::above(x,level.high,Quad::above(x,rise*level.high,fast,attack),release));
   sustained.approach(Quad::min(state.high,rise*x),slow);
  }
  state.store(state_);sustained.store(sustained_);
 }
 // One sample for the first or the last two lanes only; the others stay.
 void runHalf(const float* in,bool last) noexcept {
  const auto state=state_,sustained=sustained_;run(in,1);
  const std::size_t keep=last?0:2;
  for(std::size_t i=keep;i<keep+2;++i){state_.high[i]=state.high[i];state_.low[i]=state.low[i];sustained_.high[i]=sustained.high[i];sustained_.low[i]=sustained.low[i];}
 }
};
// The windowed RMS of EnvelopeFollower for two channels: levels in, RMS out, both in place.
class RmsPair {
 alignas(16) float high_[4]{},low_[4]{};float window_=1;
public:
 void configure(const EnvelopeFollower& like) noexcept {window_=float(like.steps().window);}
 void reset() noexcept {std::fill_n(high_,4,0.f);std::fill_n(low_,4,0.f);}
 double square(std::size_t channel) const noexcept {return double(high_[channel])+low_[channel];}
 void set(std::size_t channel,double square) noexcept {high_[channel]=float(square);low_[channel]=float(square-high_[channel]);}
 void run(float* a,float* b,std::size_t n) noexcept {
  Quad high=Quad::load(high_),low=Quad::load(low_);const Quad k=Quad::of(window_);
  for(std::size_t i=0;i<n;++i){
   const float both[4]={a[i],b[i],0,0};const Quad x=Quad::load(both),step=k*(x*x-high)+low,sum=high+step;low=step-(sum-high);high=sum;
   float out[4];Quad::root(Quad::max(high,Quad::of(0))).store(out);a[i]=out[0];b[i]=out[1];
  }
  const Quad tiny=Quad::of(1e-36f),zero=Quad::of(0);
  Quad::above(high,tiny,low,zero).store(low_);Quad::above(high,tiny,high,zero).store(high_);
 }
};
}

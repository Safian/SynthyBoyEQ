#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <EnvelopeFollower/Quad.h>
#include <Biquad/Lanes.h>
#include <Biquad/StateVariable.h>
#include <algorithm>
#include <array>
#include <complex>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif
// The filter of a moving gain. Behind the static band H (matched design, static gain gs) it applies C(gd)=H(gs+gd)/H(gs), so
// both together are H at the gain gs+gd. Where nothing needs the static band by itself, it carries it: it runs H(gs+gd) in one
// piece, in half the sections or fewer, and the static filter rests.
namespace synthyboy::dsp {
constexpr bool dynamicType(FilterType t) noexcept {return t==FilterType::Bell||t==FilterType::LowShelf||t==FilterType::HighShelf||t==FilterType::TiltShelf;}
inline std::optional<BiquadCoefficients> dynamicBand(double fs,FilterType type,double f,double q,double gainDb) noexcept {
 switch(type){
 case FilterType::Bell:return bell(fs,f,q,gainDb);
 case FilterType::LowShelf:return lowShelf(fs,f,q,gainDb);
 case FilterType::HighShelf:return highShelf(fs,f,q,gainDb);
 case FilterType::TiltShelf:return tiltShelf(fs,f,q,gainDb);
 default:return {};
 }
}
// H(g) in full: one section at 0 or 12 dB/oct, a cascade at the steeper slopes and at the 6 dB/oct shelf. The number of sections
// does not depend on the gain. `slope` is on the grid of sectionSlope.
using BandSections=SectionDesign<cutMaxSections>;
inline std::optional<BandSections> dynamicSections(double fs,FilterType type,double f,double slope,double q,double gainDb) noexcept {
 if(slope==0||slope==12){const auto one=dynamicBand(fs,type,f,q,gainDb);if(!one)return {};BandSections s;s.coefficients[0]=*one;s.count=1;return s;}
 if(!dynamicType(type)||sectionSlope(type,slope)!=slope)return {};
 const auto order=static_cast<unsigned>(slope);
 return type==FilterType::Bell?butterworthBellSections(fs,f,order,q,gainDb):butterworthShelf(fs,f,order,type!=FilterType::LowShelf,q,gainDb,type==FilterType::TiltShelf);
}
inline constexpr std::size_t dynamicMaxSections=2*cutMaxSections;
// C(gd) as sections in series: none for a disabled band. For each section of H it is one over a flat static band, else the zeros
// of H(gs+gd) over those of H(gs) and then the poles of H(gs) over those of H(gs+gd). Each is exactly 1 at gd=0.
struct DynamicShape {
 std::array<BiquadCoefficients,dynamicMaxSections> section{};std::size_t count=0;
 std::complex<double> response(std::complex<double> z1) const noexcept {
  std::complex<double> h{1};
  for(std::size_t i=0;i<count;++i)h*=section[i].response(z1);
  return h;
 }
 std::complex<double> response(double radians) const noexcept {return response(std::polar(1.,-radians));}
};
// `base` is H(gs), needed when gs is not 0.
inline std::optional<DynamicShape> dynamicShape(double fs,FilterType type,double f,double slope,double q,double staticDb,double gainDb,const BandSections& base) noexcept {
 const auto target=dynamicSections(fs,type,f,slope,q,staticDb+gainDb);if(!target)return {};
 DynamicShape out;
 for(std::size_t m=0;m<target->count;++m){
  const auto& t=target->coefficients[m];const auto& s=base.coefficients[m];
  if(staticDb==0){out.section[out.count++]=t;continue;}
  out.section[out.count++]={t.b0/s.b0,t.b1/s.b0,t.b2/s.b0,s.b1/s.b0,s.b2/s.b0};
  out.section[out.count++]={1,s.a1,s.a2,t.a1,t.a2};
 }
 for(std::size_t i=0;i<out.count;++i){auto& c=out.section[i];if(gainDb==0&&staticDb!=0){c.b0=1;c.b1=c.a1;c.b2=c.a2;}if(!c.valid())return {};}
 return out;
}
// The state variable form of a section as the table keeps it: the numerator n0 s^2+n1 s+n2 over s^2+k s+1, n0 apart. The filter
// stays stable while g>0 and k>0 change in any way (A. Wishnick, Time-Varying Filters for Musical Applications, DAFx 2014), and every
// blend of two valid sets keeps both positive. These terms blend well between designs: n0 and n2 are the gains at Nyquist and at 0 Hz,
// one of which mostly stands still. The terms of SvfSection do not, near Nyquist and with a high Q they nearly cancel.
struct SvfTerms {float g,k,n1,n2;};
static_assert(sizeof(SvfTerms)==4*sizeof(float));
// The same section over n0, as its filter uses it. With the states z0 and z1 and d=g(g+k), u is a(z0+g(x-z1)) with a=2/(1+d), the
// output is x+p u+q z1 and the states go on with u-z0 and z1+g u: 11 operations. `e` is 2-a: for a corner of a few Hz with a high Q
// it keeps the digits that a would lose in single precision. The factors n0 of a cascade are one gain behind it.
struct SvfSection {float g,e,p,q;};
struct SvfBlend {alignas(16) std::array<SvfTerms,dynamicMaxSections> at;alignas(16) std::array<float,dynamicMaxSections> n0;};
struct SvfSet {
 alignas(16) std::array<SvfSection,dynamicMaxSections> at;float gain;
 static_assert(dynamicMaxSections%4==0);
 void copy(const SvfSet& x,std::size_t count) noexcept {std::copy_n(x.at.begin(),count,at.begin());gain=x.gain;}
 void from(const SvfBlend& t,std::size_t count) noexcept {
#if defined(__ARM_NEON)
  // Four sections at a time. A division blocks the scalar unit of an ARMv7 core; an estimate and Newton steps (ARM ARM, VRECPE and
  // VRECPS) do not.
  const auto inverse=[](float32x4_t x){auto r=vrecpeq_f32(x);r=vmulq_f32(r,vrecpsq_f32(x,r));return vmulq_f32(r,vrecpsq_f32(x,r));};
  for(std::size_t s=0;s<count;s+=4){
   auto x=vld4q_f32(&t.at[s].g);const auto g=x.val[0],k=x.val[1],n0=vld1q_f32(&t.n0[s]),one=inverse(n0);
   const auto d=vmulq_f32(g,vaddq_f32(g,k)),half=vmulq_f32(d,inverse(vaddq_f32(vdupq_n_f32(1),d)));
   const auto m=vmulq_f32(vmlsq_f32(x.val[2],n0,k),one),q=vmulq_f32(vsubq_f32(x.val[3],n0),one);
   x.val[1]=vaddq_f32(half,half);x.val[2]=vmulq_n_f32(vmlaq_f32(m,q,g),.5f);x.val[3]=q;
   vst4q_f32(&at[s].g,x);
  }
  gain=1;for(std::size_t s=0;s<count;++s)gain*=t.n0[s];
#else
  gain=1;for(std::size_t s=0;s<count;++s)gain*=t.n0[s];
  for(std::size_t s=0;s<count;++s){
   const auto& x=t.at[s];const float n0=t.n0[s],d=x.g*(x.g+x.k),q=(x.n2-n0)/n0;
   at[s]={x.g,2*(d/(1+d)),.5f*((x.n1-n0*x.k)/n0+q*x.g),q};
  }
#endif
 }
};
// Designs over gd from 0 to the Range, made on the control thread and read on the audio thread, in both forms: the band in one piece,
// and what is missing from the static band to it. A node lies on gs+gd=0, where the parameters of the static designs have a corner.
// Behind a flat static band both are the same, else the second has two sections for each section of H: the first moves the zeros, the
// second the poles. A section of a cascade takes only its share of the gain, so a cascade needs fewer nodes for the same accuracy
// and all of them fit the same storage.
class DynamicTable {
public:
 static constexpr std::size_t maxPoints=49,capacity=288,leadCapacity=392;
private:
 alignas(16) std::array<SvfTerms,capacity> terms_{};std::array<float,leadCapacity> lead_{};   // g, k, n1, n2 of each section, and n0 in groups of four
 double span_=0,split_=0,below_=0,beyond_=0;std::size_t splitIndex_=0,count_=0,stride_=0,leadStride_=0,points_=2;double straight_=0;bool flat_=true,close_=true;
 const SvfTerms& at(std::size_t point,std::size_t section) const noexcept {return terms_[point*stride_+section];}
 // A cubic between two nodes adds at most .32 of a third one with the wrong sign (for even nodes: x(1-x)(3-x)/2 at a border, twice
 // .064 inside). As long as g and k of neighbours are within a factor of 1.25, it stays over half of the smaller one by itself.
 static constexpr std::size_t groups(std::size_t sections) noexcept {return (sections+3)/4*4;}
 static bool near(float a,float b) noexcept {return a<1.25f*b&&b<1.25f*a;}
public:
 // Sections behind the static band, and those of the band in one piece.
 std::size_t sections(bool whole) const noexcept {return whole||flat_?count_:2*count_;}
 // The static band is flat.
 bool flat() const noexcept {return flat_;}
 // Two reads up to this many dB apart may be joined by a straight line of g, e, p and q.
 double straight() const noexcept {return straight_;}
 bool design(double fs,FilterType type,double f,double slope,double q,double staticDb,double rangeDb) noexcept {
  const auto base=dynamicSections(fs,type,f,slope,q,staticDb);if(!base)return false;
  split_=0;splitIndex_=0;flat_=staticDb==0;count_=base->count;stride_=flat_?count_:3*count_;leadStride_=groups(count_)+(flat_?0:groups(2*count_));points_=std::min(maxPoints,capacity/(3*count_));
  const double span=std::abs(rangeDb),corner=rangeDb<0?staticDb:-staticDb;const std::size_t points=points_;span_=span;
  if(corner>0&&corner<span){split_=corner;splitIndex_=std::clamp<std::size_t>(std::size_t(std::lround(corner/span*(points-1))),1,points-2);}
  below_=split_>0?double(splitIndex_)/split_:0;beyond_=span>split_?double(points-1-splitIndex_)/(span-split_):0;
  const auto put=[&](std::size_t point,bool behind,std::size_t section,const BiquadCoefficients& c){
   const auto f=StateVariableForm::from(c);
   terms_[point*stride_+(behind?count_:0)+section]={float(f.g),float(f.k),float(f.n1),float(f.n2)};lead_[point*leadStride_+(behind?groups(count_):0)+section]=float(f.n0);
  };
  for(std::size_t i=0;i<points;++i){
   const double amount=i<splitIndex_?split_*double(i)/double(splitIndex_):split_+(span-split_)*double(i-splitIndex_)/double(points-1-splitIndex_);
   const double gd=std::copysign(amount,rangeDb);
   const auto whole=dynamicSections(fs,type,f,slope,q,staticDb+gd);const auto shape=dynamicShape(fs,type,f,slope,q,staticDb,gd,*base);if(!whole||!shape)return false;
   for(std::size_t s=0;s<count_;++s)put(i,false,s,whole->coefficients[s]);
   if(!flat_)for(std::size_t s=0;s<2*count_;++s)put(i,true,s,shape->section[s]);
   }
  // Nothing at gd=0, to the last bit.
  for(std::size_t s=flat_?0:count_;s<stride_;++s){terms_[s].n1=terms_[s].k;terms_[s].n2=1;}
  std::fill(lead_.begin()+(flat_?0:groups(count_)),lead_.begin()+leadStride_,1.f);
  // On a line of e over g the filter has less damping than its ends: at most .75 g r^2 less for a relative change r of g (the second
  // derivative of 1/(1+g^2)). The line is short enough to leave two thirds of k.
  close_=true;straight_=2;
  for(std::size_t i=0;i+1<points;++i)for(std::size_t s=0;s<stride_;++s){
   const auto& a=at(i,s);const auto& b=at(i+1,s);close_=close_&&near(a.g,b.g)&&near(a.k,b.k);
   const double width=(i<splitIndex_?1/below_:1/beyond_),low=std::min(a.g,b.g),high=std::max(a.g,b.g),change=(high-low)/(low*width);
   if(change*change*4*.75*high>std::min(a.k,b.k)/3.)straight_=std::min(straight_,std::sqrt(std::min(a.k,b.k)/(3*.75*high))/change);
  }
  return true;
 }
 // gainDb between 0 and the Range. Cubic through four nodes on one side of the corner. `whole` gives H(gs+gd), else what is
 // missing from H(gs) to it.
 void read(double gainDb,bool whole,SvfSet& out) const noexcept {
  const double amount=std::min(std::abs(gainDb),span_);const std::size_t points=points_;
  const double position=amount<split_?amount*below_:double(splitIndex_)+(amount-split_)*beyond_;
  const std::size_t i=std::min(std::size_t(position),points-2),low=i<splitIndex_?0:splitIndex_,high=i<splitIndex_?splitIndex_:points-1;
  const bool cubic=high-low>=3;const std::size_t first=cubic?std::clamp<std::size_t>(i?i-1:0,low,high-3):i;
  const float x=float(position-double(first));
  std::array<float,4> w{1-x,x,0,0};
  if(cubic){constexpr float sixth=1.f/6;const float a=x-1,b=x-2,c=x-3;w={x==0?1.f:-a*b*c*sixth,x*b*c*.5f,-x*a*c*.5f,x*a*b*sixth};}
  const bool behind=!whole&&!flat_;const std::size_t offset=behind?count_:0,count=sections(whole),nodes=cubic?4:2;
  const SvfTerms* from=&at(first,offset);const float* lead=&lead_[first*leadStride_+(behind?groups(count_):0)];SvfBlend mix;
#if defined(__ARM_NEON)
  const auto blend=[&](const float* x,std::size_t stride){
   auto sum=vmulq_n_f32(vld1q_f32(x),w[0]);for(std::size_t p=1;p<nodes;++p)sum=vmlaq_n_f32(sum,vld1q_f32(x+p*stride),w[p]);return sum;
  };
  for(std::size_t s=0;s<count;++s)vst1q_f32(&mix.at[s].g,blend(&from[s].g,4*stride_));
  for(std::size_t s=0;s<count;s+=4)vst1q_f32(&mix.n0[s],blend(lead+s,leadStride_));
#else
  const auto blend=[&](const float* x,std::size_t stride){float sum=x[0]*w[0];for(std::size_t p=1;p<nodes;++p)sum+=x[p*stride]*w[p];return sum;};
  for(std::size_t s=0;s<count;++s){const auto& t=from[s];mix.at[s]={blend(&t.g,4*stride_),blend(&t.k,4*stride_),blend(&t.n1,4*stride_),blend(&t.n2,4*stride_)};mix.n0[s]=blend(lead+s,leadStride_);}
#endif
  // A cubic may overshoot; g and k stay positive whatever the designs are.
  if(!close_)for(std::size_t s=0;s<count;++s){
   auto& t=mix.at[s];const auto& u=at(i,offset+s);const auto& v=at(i+1,offset+s);
   t.g=std::max(t.g,.5f*std::min(u.g,v.g));t.k=std::max(t.k,.5f*std::min(u.k,v.k));
  }
  out.from(mix,count);
 }
};
// The running filter of one band, one or two channels. A new target is reached in `steps` equal moves of `stride` samples.
class DynamicFilter {
public:
 static constexpr unsigned steps=4,stride=4,period=steps*stride;
 // A whole callback of an MPC: the plans of two channels then take most of the nearest cache, and a longer block gains nothing.
 static constexpr std::size_t maxBlock=8*period;
private:
 // The coefficients as the filter runs them: c is a g.
 struct Section {double g,a,c,p,q;};
 struct Sections {
  std::array<Section,dynamicMaxSections> at;double gain;
  void from(const SvfSet& t,std::size_t count) noexcept {for(std::size_t s=0;s<count;++s){const auto& x=t.at[s];const double g=x.g,a=2-double(x.e);at[s]={g,a,a*g,x.p,x.q};}gain=t.gain;}
  void copy(const Sections& x,std::size_t count) noexcept {std::copy_n(x.at.begin(),count,at.begin());gain=x.gain;}
 };
 static constexpr double part=1./steps;
 // Where the filter is, and where it goes.
 Sections now_;SvfSet goal_;
 // By channel and place. The moving poles of section m of H are at 2m+1 in every form, what stands before them at 2m.
 std::array<std::array<IntegratorState,dynamicMaxSections>,2> state_{};
 unsigned left_=0;double aimed_=0,from_=0;std::size_t count_=0;bool whole_=false,flat_=true,straight_=true;
 std::size_t place(std::size_t s) const noexcept {return whole_||flat_?2*s+1:s;}
 // The next `n` sets on the way, at last the goal itself: equal parts of a straight way, or a long way over the designs in between.
 // `last` is the set the filter stands on.
 void step(const DynamicTable& table,const Sections& last,Sections* to,unsigned n) noexcept {
  if(!straight_){
   for(unsigned k=0;k<n;++k){SvfSet x;if(--left_)table.read(aimed_+(from_-aimed_)*left_/steps,whole_,x);to[k].from(left_?x:goal_,count_);}
   return;
  }
  const bool arrives=n==left_;const unsigned parts=arrives?n-1:n;const double rest=left_==steps?part:1./left_;
  for(std::size_t s=0;s<count_;++s){
   const auto& x=last.at[s];const auto& y=goal_.at[s];double g=x.g,a=x.a,p=x.p,q=x.q;const double g1=y.g,a1=2-double(y.e),p1=y.p,q1=y.q;
   const double dg=(g1-g)*rest,da=(a1-a)*rest,dp=(p1-p)*rest,dq=(q1-q)*rest;
   for(unsigned k=0;k<parts;++k){g+=dg;a+=da;p+=dp;q+=dq;to[k].at[s]={g,a,a*g,p,q};}
   if(arrives)to[n-1].at[s]={g1,a1,a1*g1,p1,q1};
  }
  double gain=last.gain;const double d=(goal_.gain-gain)*rest;
  for(unsigned k=0;k<parts;++k)to[k].gain=gain+=d;
  if(arrives)to[n-1].gain=goal_.gain;
  left_-=n;
 }
 // The coefficients of each sample of a block, laid piece by piece while the gain moves (see lay), before the filter runs.
 // Without a move `at` stays empty.
 struct Plan {std::array<Sections,maxBlock/stride+1> made;std::array<const Sections*,maxBlock> at;std::size_t count=0,n=0;};
 void finish(const Plan& p) noexcept {if(p.count)now_.copy(p.made[p.count-1],count_);}
 // W sections of a cascade at once, each one sample behind the one before it. A section waits for its own last sample, so one
 // alone leaves most of the time of the arithmetic unit empty; the samples are the same as one after the other. Every operation
 // stands for all W sections, and u is a z0+c x-c z1 instead of a(z0+g(x-z1)): the way from one sample to the next is then two
 // operations shorter.
 template<class V,std::size_t W,bool moves,bool last> struct Wave {
  const Sections& a;const Sections& b;const Sections* const* left;const Sections* const* right;double* x1;double* x2;std::size_t s,n;
  using Lanes=std::array<V,W>;
  // The W samples on their way through the sections, each with its coefficients: sample t is in place t%W until it leaves, and
  // nothing has to be moved on.
  struct Way {
   Lanes y;std::array<const Sections*,W> u,v;
   V term(std::size_t slot,std::size_t place,double Section::*term) const noexcept {return V::of(u[slot]->at[place].*term,v[slot]->at[place].*term);}
  };
  void enter(Way& way,std::size_t slot,std::size_t t) const noexcept {
   way.y[slot]=V::load(x1+t,x2+t);way.u[slot]=moves?left[t]:&a;way.v[slot]=moves?right[t]:&b;
  }
  void leave(const Way& way,std::size_t slot,std::size_t t) const noexcept {
   V y=way.y[slot];if constexpr(last)y=y*V::of(way.u[slot]->gain,way.v[slot]->gain);
   y.store(x1+t,x2+t);
  }
  static constexpr std::size_t slot(std::size_t step,std::size_t J) noexcept {return (step+W-J)%W;}
  // Step i at the border of the block, for the sections that have a sample.
  template<std::size_t J> void one(std::size_t i,Way& way,Lanes& z0,Lanes& z1) const noexcept {
   if(i<J||i-J>=n)return;
   const std::size_t k=slot(i,J);if(J==0)enter(way,k,i);
   const V c=way.term(k,s+J,&Section::c),x=way.y[k],w=V::sub(V::add(way.term(k,s+J,&Section::a)*z0[J],c,x),c,z1[J]);
   way.y[k]=V::add(V::add(x,way.term(k,s+J,&Section::q),z1[J]),way.term(k,s+J,&Section::p),w);
   z0[J]=w-z0[J];z1[J]=V::add(z1[J],way.term(k,s+J,&Section::g),w);
   if(J+1==W)leave(way,k,i-J);
  }
  // Step i between them, with i%W=step.
  template<std::size_t step,std::size_t... J> void all(std::size_t i,Way& way,Lanes& z0,Lanes& z1,std::index_sequence<J...>) const noexcept {
   enter(way,step,i);
   Lanes w{way.term(slot(step,J),s+J,&Section::a)*z0[J]...};
   ((w[J]=V::add(w[J],way.term(slot(step,J),s+J,&Section::c),way.y[slot(step,J)])),...);
   ((w[J]=V::sub(w[J],way.term(slot(step,J),s+J,&Section::c),z1[J])),...);
   ((way.y[slot(step,J)]=V::add(way.y[slot(step,J)],way.term(slot(step,J),s+J,&Section::q),z1[J])),...);
   ((z0[J]=w[J]-z0[J]),...);
   ((z1[J]=V::add(z1[J],way.term(slot(step,J),s+J,&Section::g),w[J])),...);
   ((way.y[slot(step,J)]=V::add(way.y[slot(step,J)],way.term(slot(step,J),s+J,&Section::p),w[J])),...);
   leave(way,slot(step,W-1),i-(W-1));
  }
  template<std::size_t... J> void operator()(DynamicFilter& f,DynamicFilter& h,unsigned c1,unsigned c2,std::index_sequence<J...> each) const noexcept {
   Lanes z0{V::load(&f.state(c1,s+J)[0],&h.state(c2,s+J)[0])...},z1{V::load(&f.state(c1,s+J)[1],&h.state(c2,s+J)[1])...};
   Way way;std::size_t i=0;
   for(;i<std::min(W,n);++i)(one<J>(i,way,z0,z1),...);
   if(i+W<=n){
    // Copies of their own stay in registers.
    Lanes p=z0,q=z1;Way w=way;
    for(;i+W<=n;i+=W)(all<J>(i+J,w,p,q,each),...);
    z0=p;z1=q;way=w;
   }
   for(;i<n+W-1;++i)(one<J>(i,way,z0,z1),...);
   ((z0[J].store(&f.state(c1,s+J)[0],&h.state(c2,s+J)[0]),z1[J].store(&f.state(c1,s+J)[1],&h.state(c2,s+J)[1])),...);
  }
 };
 IntegratorState& state(unsigned channel,std::size_t s) noexcept {return state_[channel][place(s)];}
 template<class V,bool moves> static void cascade(DynamicFilter& a,DynamicFilter& b,const Plan& p,const Plan& q,double* x1,double* x2,unsigned c1,unsigned c2) noexcept {
  const auto wave=[&](auto width,std::size_t s){
   constexpr std::size_t W=decltype(width)::value;const auto run=[&](auto last){Wave<V,W,moves,decltype(last)::value>{a.now_,b.now_,p.at.data(),q.at.data(),x1,x2,s,p.n}(a,b,c1,c2,std::make_index_sequence<W>{});};
   if(s+W==a.count_)run(std::true_type{});else run(std::false_type{});
   return W;
  };
  std::size_t s=0;
  while(s+4<=a.count_)s+=wave(std::integral_constant<std::size_t,4>{},s);
  if(s+2<=a.count_)s+=wave(std::integral_constant<std::size_t,2>{},s);
  if(s<a.count_)wave(std::integral_constant<std::size_t,1>{},s);
 }
 template<class V> static void run(DynamicFilter& a,DynamicFilter& b,Plan& p,Plan& q,double* x1,double* x2,unsigned c1=0,unsigned c2=1) noexcept {
  if(!p.count&&!q.count)return cascade<V,false>(a,b,p,q,x1,x2,c1,c2);
  if(!p.count)std::fill_n(p.at.begin(),p.n,&a.now_);
  if(!q.count)std::fill_n(q.at.begin(),q.n,&b.now_);
  cascade<V,true>(a,b,p,q,x1,x2,c1,c2);
 }
 // Ends a block. A value that is not finite stays in the histories: it restarts the channel, and the block is silent. Histories too
 // small to matter end.
 Magnitude histories(unsigned channel) const noexcept {return Magnitude{}.add(state_[channel][0].data(),2*(place(count_-1)+1));}
 void settle(unsigned channel,std::uint32_t size,double* x,std::size_t n) noexcept {
  if(size>=Magnitude::notFinite){state_[channel]={};std::fill_n(x,n,0.);}else if(size<Magnitude::negligible)state_[channel]={};
 }
 static void settle(DynamicFilter& a,DynamicFilter& b,double* l,double* r,std::size_t n) noexcept {
  const auto top=Magnitude::of(a.histories(0),b.histories(1),{},{});a.settle(0,top[0],l,n);b.settle(1,top[1],r,n);
 }
 static void both(DynamicFilter& a,DynamicFilter& b,Plan& p,Plan& q,double* l,double* r) noexcept {
#if !defined(__aarch64__)
  // Two scalar channels with four sections at once need more registers than there are: one after the other is faster.
  if(a.count_>2){run<Mono>(a,a,p,p,l,l,0,0);run<Mono>(b,b,q,q,r,r,1,1);return;}
#endif
  run<Pair>(a,b,p,q,l,r);
 }
public:
 void reset() noexcept {state_={};}
 bool whole() const noexcept {return whole_;}
 // At once at a gain. A change between the two forms starts from silence.
 void jump(const DynamicTable& table,double gainDb,bool whole) noexcept {
  if(whole!=whole_)state_={};
  whole_=whole;flat_=table.flat();count_=table.sections(whole);aimed_=gainDb;left_=0;
  SvfSet x;table.read(gainDb,whole,x);now_.from(x,count_);
 }
 class Path {
  friend class DynamicFilter;Plan plan;
 public:
  Path() noexcept {}
 };
 // A new goal from the next sample on. A filter that stands on it already stays as it is.
 void aim(const DynamicTable& table,double gainDb) noexcept {
  if(gainDb==aimed_&&!left_)return;
  table.read(gainDb,whole_,goal_);straight_=std::abs(gainDb-aimed_)<=table.straight();
  from_=aimed_;aimed_=gainDb;left_=steps;
 }
 // The next n samples of a block, up to maxBlock in all: the filter moves on after `until` of them and then every `stride` ones.
 void lay(const DynamicTable& table,Path& path,std::size_t until,std::size_t n) noexcept {
  auto& p=path.plan;
  if(!left_&&!p.count){p.n+=n;return;}
  const Sections* now=p.count?&p.made[p.count-1]:&now_;
  if(!p.count)std::fill_n(p.at.begin(),p.n,now);
  // The set from sample `until` on, and the ones after it.
  const unsigned more=n>until?std::min<unsigned>(left_,unsigned((n-until+stride-1)/stride)):0;
  auto* next=&p.made[p.count];if(more)step(table,*now,next,more);p.count+=more;
  auto at=p.at.begin()+p.n;p.n+=n;
  if(!more){std::fill_n(at,n,now);return;}
  at=std::fill_n(at,until,now);
  for(unsigned k=0;k+1<more;++k)at=std::fill_n(at,stride,next+k);
  std::fill(at,p.at.begin()+p.n,next+more-1);
 }
 // Runs what lay() has laid, in place: one channel, two channels, or two channels with a filter of their own each.
 void process(Path& path,double* x) noexcept {auto& p=path.plan;run<Mono>(*this,*this,p,p,x,x,0,0);finish(p);settle(0,Magnitude::of(histories(0),{},{},{})[0],x,p.n);}
 void process(Path& path,double* l,double* r) noexcept {
  auto& p=path.plan;both(*this,*this,p,p,l,r);finish(p);settle(*this,*this,l,r,p.n);
 }
 static void process(DynamicFilter& left,DynamicFilter& right,Path& a,Path& b,double* l,double* r) noexcept {
  auto& p=a.plan;auto& q=b.plan;both(left,right,p,q,l,r);left.finish(p);right.finish(q);settle(left,right,l,r,p.n);
 }
 // Filter states only, each channel from the filter that ran it; the coefficients stay. Meaningful between filters of the same
 // band, slope, placement and form.
 void adoptState(const DynamicFilter& left,const DynamicFilter& right) noexcept {state_={left.state_[0],right.state_[1]};}
 // The states of the poles of section m, which are those of the static filter where this one runs the band in one piece.
 const IntegratorState& poles(unsigned channel,std::size_t m) const noexcept {return state_[channel][2*m+1];}
 void setPoles(unsigned channel,std::size_t m,const IntegratorState& z) noexcept {state_[channel][2*m+1]=z;}
};
}

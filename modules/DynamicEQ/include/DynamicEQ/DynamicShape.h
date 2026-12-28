#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <algorithm>
#include <array>
#include <complex>
// The filter of a moving gain. It stands behind the static band H (matched design, static gain gs) and applies
// C(gd)=H(gs+gd)/H(gs), so both together are H at the gain gs+gd.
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
// C(gd) as sections in series: none for a disabled band, one over a flat static band, else the zeros of H(gs+gd) over those
// of H(gs) and then the poles of H(gs) over those of H(gs+gd). Each is exactly 1 at gd=0.
struct DynamicShape {
 std::array<BiquadCoefficients,2> section{};std::size_t count=0;
 std::complex<double> response(std::complex<double> z1) const noexcept {
  std::complex<double> h{1};
  for(std::size_t i=0;i<count;++i)h*=section[i].response(z1);
  return h;
 }
 std::complex<double> response(double radians) const noexcept {return response(std::polar(1.,-radians));}
};
// `base` is H(gs), needed when gs is not 0.
inline std::optional<DynamicShape> dynamicShape(double fs,FilterType type,double f,double q,double staticDb,double gainDb,const BiquadCoefficients& base) noexcept {
 const auto target=dynamicBand(fs,type,f,q,staticDb+gainDb);if(!target)return {};
 const auto& t=*target;const auto& s=base;DynamicShape out;
 if(staticDb==0){out.section[0]=t;out.count=1;return out;}
 out.section={BiquadCoefficients{t.b0/s.b0,t.b1/s.b0,t.b2/s.b0,s.b1/s.b0,s.b2/s.b0},BiquadCoefficients{1,s.a1,s.a2,t.a1,t.a2}};out.count=2;
 if(gainDb==0)for(auto& c:out.section){c.b0=1;c.b1=c.a1;c.b2=c.a2;}
 return out.section[0].valid()&&out.section[1].valid()?std::optional<DynamicShape>{out}:std::nullopt;
}
// Trapezoidal state variable filter (A. Simper, SvfLinearTrapOptimised2, Cytomic 2013). Any stable biquad has exactly one
// such form. It stays stable while g>0 and k>0 change in any way (A. Wishnick, Time-Varying Filters for Musical
// Applications, DAFx 2014), and every blend of two valid sets keeps both positive.
// The numerator is kept as n0 s^2+n1 s+n2 over s^2+k s+1. Those blend well between designs, the mix gains of the filter
// (n0, n1-n0 k, n2-n0) do not: near Nyquist they are large and nearly cancel.
struct SvfTerms {
 float g=1,k=1,n0=1,n1=1,n2=1;
 static SvfTerms from(const BiquadCoefficients& c) noexcept {
  const double low=1-c.a1+c.a2,high=1+c.a1+c.a2,g=std::sqrt(high/low),k=2*(1-c.a2)/std::sqrt(high*low);
  const double n0=(c.b0-c.b1+c.b2)/low,n1=2*(c.b0-c.b2)/(g*low),n2=(c.b0+c.b1+c.b2)/high;
  return {float(g),float(k),float(n0),float(n1),float(n2)};
 }
};
// Designs over gd from 0 to the Range, made on the control thread and read on the audio thread. A node lies on gs+gd=0,
// where the parameters of the static designs have a corner. Index 1 holds the moving poles, index 0 the second section.
class DynamicTable {
public:
 static constexpr std::size_t points=49;
 using Entry=std::array<SvfTerms,2>;
private:
 std::array<Entry,points> entry_{};double range_=0,split_=0;std::size_t splitIndex_=0,sections_=0;
public:
 std::size_t sections() const noexcept {return sections_;}
 bool design(double fs,FilterType type,double f,double q,double staticDb,double rangeDb) noexcept {
  const auto base=dynamicBand(fs,type,f,q,staticDb);if(!base)return false;
  range_=rangeDb;split_=0;splitIndex_=0;sections_=staticDb==0?1:2;
  const double span=std::abs(rangeDb),corner=rangeDb<0?staticDb:-staticDb;
  if(corner>0&&corner<span){split_=corner;splitIndex_=std::clamp<std::size_t>(std::size_t(std::lround(corner/span*(points-1))),1,points-2);}
  for(std::size_t i=0;i<points;++i){
   const double amount=i<splitIndex_?split_*double(i)/double(splitIndex_):split_+(span-split_)*double(i-splitIndex_)/double(points-1-splitIndex_);
   const auto shape=dynamicShape(fs,type,f,q,staticDb,std::copysign(amount,rangeDb),*base);if(!shape)return false;
   for(std::size_t s=0;s<sections_;++s)entry_[i][2-sections_+s]=SvfTerms::from(shape->section[s]);
  }
  for(auto& s:entry_[0]){s.n0=s.n2=1;s.n1=s.k;}
  return true;
 }
 // gainDb between 0 and the Range. Cubic through four nodes on one side of the corner.
 void read(double gainDb,Entry& out) const noexcept {
  const double span=std::abs(range_),amount=std::min(std::abs(gainDb),span);
  const double position=amount<split_?amount/split_*double(splitIndex_):span>split_?double(splitIndex_)+(amount-split_)/(span-split_)*double(points-1-splitIndex_):0.;
  const std::size_t i=std::min(std::size_t(position),points-2),low=i<splitIndex_?0:splitIndex_,high=i<splitIndex_?splitIndex_:points-1;
  const bool cubic=high-low>=3;const std::size_t first=cubic?std::clamp<std::size_t>(i?i-1:0,low,high-3):i,count=cubic?4:2;
  std::array<float,4> weight{1,1,1,1};const float x=float(position-double(first));
  for(std::size_t n=0;n<count;++n)for(std::size_t m=0;m<count;++m)if(m!=n)weight[n]*=(x-float(m))/(float(n)-float(m));
  for(std::size_t s=2-sections_;s<2;++s){
   SvfTerms sum{0,0,0,0,0};
   for(std::size_t n=0;n<count;++n){const auto& t=entry_[first+n][s];sum.g+=weight[n]*t.g;sum.k+=weight[n]*t.k;sum.n0+=weight[n]*t.n0;sum.n1+=weight[n]*t.n1;sum.n2+=weight[n]*t.n2;}
   // A cubic may overshoot; g and k stay positive whatever the designs are.
   sum.g=std::max(sum.g,.5f*std::min(entry_[i][s].g,entry_[i+1][s].g));sum.k=std::max(sum.k,.5f*std::min(entry_[i][s].k,entry_[i+1][s].k));
   out[s]=sum;
  }
 }
};
// The running filter of one band, one or two channels. A new target is reached in `steps` equal moves.
class DynamicFilter {
public:
 static constexpr unsigned steps=4;
private:
 struct Section {double g=1,k=1,n0=1,n1=1,n2=1,a1=0,a2=0,a3=0,m1=0,m2=0;
  void prepare() noexcept {a1=1/(1+g*(g+k));a2=g*a1;a3=g*a2;m1=n1-n0*k;m2=n2-n0;}
 };
 std::array<Section,2> now_{};DynamicTable::Entry target_{};std::array<std::array<std::array<double,2>,2>,2> state_{};
 unsigned left_=0;std::size_t first_=1;
 static void assign(Section& s,const SvfTerms& t) noexcept {s.g=t.g;s.k=t.k;s.n0=t.n0;s.n1=t.n1;s.n2=t.n2;}
public:
 void reset() noexcept {state_={};}
 void jump(const DynamicTable& table,double gainDb) noexcept {
  first_=2-table.sections();table.read(gainDb,target_);left_=0;
  for(std::size_t s=first_;s<2;++s){assign(now_[s],target_[s]);now_[s].prepare();}
 }
 void aim(const DynamicTable& table,double gainDb) noexcept {table.read(gainDb,target_);left_=steps;}
 void step() noexcept {
  if(!left_)return;
  const double part=1./left_--;
  for(std::size_t s=first_;s<2;++s){auto& n=now_[s];const auto& t=target_[s];
   if(!left_)assign(n,t);
   else{n.g+=(t.g-n.g)*part;n.k+=(t.k-n.k)*part;n.n0+=(t.n0-n.n0)*part;n.n1+=(t.n1-n.n1)*part;n.n2+=(t.n2-n.n2)*part;}
   n.prepare();
  }
 }
 double process(unsigned channel,double x) noexcept {
  for(std::size_t s=first_;s<2;++s){const auto& n=now_[s];auto& z=state_[s][channel];
   const double v3=x-z[1],v1=n.a1*z[0]+n.a2*v3,v2=z[1]+n.a2*z[0]+n.a3*v3,n1=2*v1-z[0],n2=2*v2-z[1];
   if(std::abs(n1)+std::abs(n2)<1e-300)z={};else{z[0]=n1;z[1]=n2;}
   x=n.n0*x+n.m1*v1+n.m2*v2;
  }
  // A state that overflowed is not finite in the next output either, so one look at the output is enough.
  if(!std::isfinite(x)){state_={};return 0;}
  return x;
 }
 // Filter states only; the coefficients stay. Meaningful between filters of the same band and placement.
 void adoptState(const DynamicFilter& from) noexcept {state_=from.state_;}
};
}
